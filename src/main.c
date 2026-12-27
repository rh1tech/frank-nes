/*
 * frank-nes — NES emulator for RP2350 boards with PSRAM, on frank-sdk.
 *
 * Core 0 runs the menus and QuickNES, one frame per vertical blank; core 1
 * runs the video output. A ROM is read from the SD card into PSRAM and run
 * in place. The flow: the welcome screen, then the browser; a game chosen
 * there runs until the menu is asked for (Select + Start, F12, Esc).
 *
 * Console: ~C load PATH~ runs a ROM, ~C ls [DIR]~ lists a directory,
 * ~C stat~ prints the frame timing, ~C vol N~, ~C aout OUT~, ~C ui card~;
 * frank-sdk's ~C put~ and ~C get~ copy files (frank put / frank get).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app/romdb.h"
#include "app/settings.h"
#include "app/speed.h"
#include "frank/audio.h"
#include "frank/input.h"
#include "frank/platform.h"
#include "frank/storage.h"
#include "frank/video.h"
#include "nes_audio.h"
#include "nes_input.h"
#include "nes_video.h"
#include "palettes.h"
#include "pico/stdlib.h"
#include "quicknes.h"
#include "ui/browser.h"
#include "ui/ingame.h"
#include "ui/settings_ui.h"
#include "ui/welcome.h"
#include "ui/ui_core.h"

#ifndef FRANK_BOARD_ID
#define FRANK_BOARD_ID "RP2350"
#endif
#define ROM_MAX (4u << 20)
#define CUSTOM_PALETTE "/nes/palettes/custom.pal"
#define TILE_CACHE_BYTES (1u << 20)

/* crumb stages: where the main loop is, kept over a watchdog reboot */
enum { STAGE_BOOT = 1, STAGE_LOAD, STAGE_EMULATE, STAGE_WAIT, STAGE_MENU };

static uint8_t *rom;                 /* in PSRAM */
static long rom_size;
static bool running;
static char pending_load[256];       /* from the console, taken in the loop */
static bool test_card;               /* ~C ui card~ */
static uint32_t emu_us_last, emu_us_max, frames_run, frames_late;
static char game_name[128];         /* the ROM's file name without its extension */

/* ---- settings to the emulator, sound and picture ---- */

static const palette_rgb_t *base_palette(void) {
    static const palette_rgb_t *const builtin[PAL_COUNT] = {
        palette_nes_default, palette_firebrandx, palette_wavebeam, palette_composite, palette_nes_classic,
        palette_pvm, palette_sony_cxa, palette_rgb, palette_yuv, palette_pal, NULL,
    };
    if (g_set.palette == PAL_CUSTOM) return palette_custom_loaded ? palette_custom : palette_nes_default;
    return g_set.palette < PAL_COUNT ? builtin[g_set.palette] : palette_nes_default;
}

static void apply_settings(void) {
    if (g_set.palette == PAL_CUSTOM && !palette_custom_loaded && palette_load_custom(CUSTOM_PALETTE) == 0)
        printf("palette: %s\n", CUSTOM_PALETTE);
    nes_audio_set_volume(g_set.volume * 16 / 10);
    nes_video_set_crop(g_set.overscan == OVERSCAN_16 ? 16 : g_set.overscan == OVERSCAN_8 ? 8 : 0);
    nes_video_set_crt(g_set.crt, g_set.crt_strength);
    qnes_set_sprite_limit(g_set.sprite_limit);
    qnes_set_audio_eq(g_set.audio_eq);
    qnes_set_lowpass(g_set.lowpass);
    qnes_set_bg_disabled(!g_set.bg_layer);
    unsigned mute = 0;
    for (int i = 0; i < CH_COUNT; i++) mute |= (unsigned)!g_set.channel[i] << i;   /* CH_* is QNES_CHAN_*'s order */
    qnes_set_channel_mute_mask(mute);
    qnes_set_expansion_muted(!g_set.expansion);
}

static void apply_audio_out(void) {
    static const int kind[AOUT_COUNT] = {FRANK_AUDIO_AUTO, FRANK_AUDIO_HDMI, FRANK_AUDIO_I2S, FRANK_AUDIO_PWM,
                                         FRANK_AUDIO_HAT, -1};
    if (kind[g_set.audio_out] >= 0 && frank_audio_available((frank_audio_out_t)kind[g_set.audio_out]))
        nes_audio_switch(kind[g_set.audio_out]);
    nes_audio_set_volume(g_set.audio_out == AOUT_OFF ? 0 : g_set.volume * 16 / 10);
}

/* ---- ROM loading ---- */

/* A game's own settings, /nes/overrides/<game>.ini (the settings file's
 * keys): for that game only. The settings as they were come back when it
 * is left, and nothing is saved while they are in force. */
static settings_t set_before;
static bool overrides_on;

static void overrides_apply(void) {
    char path[200], line[384];
    snprintf(path, sizeof path, "/nes/overrides/%s.ini", game_name);
    FIL f;
    if (f_open(&f, path, FA_READ) != FR_OK) return;
    set_before = g_set;
    int n = 0;
    while (f_gets(line, sizeof line, &f)) n += settings_apply_line(line);
    f_close(&f);
    overrides_on = n > 0;
    printf("overrides: %d from %s\n", n, path);
}

static void overrides_end(void) {
    if (!overrides_on) return;
    char dir[sizeof g_set.last_dir], file[sizeof g_set.last_file];   /* the browser's place stays */
    memcpy(dir, g_set.last_dir, sizeof dir);
    memcpy(file, g_set.last_file, sizeof file);
    g_set = set_before;
    memcpy(g_set.last_dir, dir, sizeof dir);
    memcpy(g_set.last_file, file, sizeof file);
    overrides_on = false;
}

/* Game Genie codes, /nes/cheats/<game>.txt: one a line, # comments */
static void cheats_apply(void) {
    char path[200], line[64];
    snprintf(path, sizeof path, "/nes/cheats/%s.txt", game_name);
    FIL f;
    if (f_open(&f, path, FA_READ) != FR_OK) return;
    int ok = 0, bad = 0;
    while (f_gets(line, sizeof line, &f)) {
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (!*p || *p == '\r' || *p == '\n' || *p == '#' || *p == ';') continue;
        char *q = p;
        while (*q && *q != '\r' && *q != '\n' && *q != ' ' && *q != '\t') q++;
        *q = 0;
        if (qnes_apply_game_genie(p) == 0) ok++;
        else bad++, printf("cheat: not a code for this game: %s\n", p);
    }
    f_close(&f);
    printf("cheats: %d applied, %d not, from %s\n", ok, bad, path);
}

static bool load_rom(const char *path) {
    frank_crumb(STAGE_LOAD, 0);
    FIL f;
    if (f_open(&f, path, FA_READ) != FR_OK) {
        printf("load: cannot open %s\n", path);
        return false;
    }
    FSIZE_t n = f_size(&f);
    if (n < 16 || n > ROM_MAX) {
        printf("load: %s: %lu bytes\n", path, (unsigned long)n);
        f_close(&f);
        return false;
    }
    if (running) {
        qnes_close();
        running = false;
    }
    free(rom);
    rom = frank_psram_malloc(n);
    if (!rom) {
        printf("load: no PSRAM for %lu bytes\n", (unsigned long)n);
        f_close(&f);
        return false;
    }
    UINT got = 0;
    FRESULT r = f_read(&f, rom, (UINT)n, &got);
    f_close(&f);
    if (r != FR_OK || got != n) {
        printf("load: read %s: error %d, %u of %lu bytes\n", path, r, got, (unsigned long)n);
        return false;
    }
    rom_size = (long)n;
    const char *slash = strrchr(path, '/');
    snprintf(game_name, sizeof game_name, "%s", slash ? slash + 1 : path);
    char *dot = strrchr(game_name, '.');
    if (dot) *dot = 0;
    overrides_end();     /* the last game's */
    overrides_apply();   /* this one's, the region too */
    qnes_set_region(g_set.region == REGION_DENDY ? QNES_REGION_DENDY : QNES_REGION_NTSC);
    if (qnes_init(NES_AUDIO_RATE) != 0 || qnes_load_rom_inplace(rom, rom_size) != 0) {
        printf("load: %s is not a ROM QuickNES runs\n", path);
        overrides_end();
        return false;
    }
    cheats_apply();
    apply_settings();
    printf("load: %s, %ld bytes, mapper %d\n", path, rom_size, (rom[6] >> 4) | (rom[7] & 0xF0));
    running = true;
    emu_us_max = 0;
    frames_run = 0;
    return true;
}

/* ---- the frame ---- */

static void post_frame(void) {
    static uint8_t rgb[256][3];
    int n = 0;
    const int16_t *pal = qnes_get_palette(&n);
    const qnes_rgb_t *colors = qnes_get_color_table();
    if (!pal || !colors) return;
    if (n > nes_video_palette_end()) n = nes_video_palette_end();
    const palette_rgb_t *base = base_palette();
    for (int i = 0; i < n; i++) {
        int idx = pal[i];
        if (idx < 0 || idx >= 512) idx = 0x0F;
        if (idx < 64) {   /* base colours from the chosen palette, emphasis from QuickNES */
            rgb[i][0] = base[idx].r;
            rgb[i][1] = base[idx].g;
            rgb[i][2] = base[idx].b;
        } else {
            rgb[i][0] = colors[idx].r;
            rgb[i][1] = colors[idx].g;
            rgb[i][2] = colors[idx].b;
        }
    }
    nes_video_post(qnes_get_pixels(), NES_W + 16, (const uint8_t (*)[3])rgb, n);
}

static void run_frame(void) {
    frank_crumb(STAGE_EMULATE, frames_run);
    uint32_t t0 = time_us_32();
    qnes_emulate_frame(nes_input_player(0, frames_run), nes_input_player(1, frames_run));
    int16_t snd[1024];
    long ns = qnes_read_samples(snd, 1024);
    if (ns > 0) nes_audio_push(snd, (int)ns);
    post_frame();
    emu_us_last = time_us_32() - t0;
    if (emu_us_last > emu_us_max) emu_us_max = emu_us_last;
    if (emu_us_last > 16600) frames_late++;
    frames_run++;
}

/* the console between frames, wherever the main loop is */
static void loop_tick(void) {
    frank_crumb_tick();
    frank_watchdog_feed();
    frank_console_poll(NULL, NULL);
    frank_input_poll();
    nes_audio_dvi_check();
}

/* ---- the game until the menu is asked for ---- */

typedef enum { PLAY_MENU, PLAY_LOADED } play_end_t;

static play_end_t play(void) {
    nes_video_set_ui(false);
    nes_input_hold();   /* the press that closed the menu or chose the game does nothing more */
    bool combo_was = true;   /* the buttons that started the game are still down */
    for (;;) {
        loop_tick();
        if (pending_load[0]) return PLAY_LOADED;
        bool combo = nes_input_menu_combo();
        if (combo && !combo_was) return PLAY_MENU;
        combo_was = combo;
        frank_crumb(STAGE_WAIT, frames_run);
        nes_video_wait_vblank();
        run_frame();
    }
}

/* ---- the paused game: its picture, save states ---- */

static uint8_t *shot;              /* 256 x 240 NES colour numbers, PSRAM */
static uint8_t nes_rgb[64][3];

/* the NES palette's colours, for the backdrop (after the settings too: the
 * palette may have changed) */
static void shot_palette(void) {
    const palette_rgb_t *base = base_palette();
    for (int i = 0; i < 64; i++) nes_rgb[i][0] = base[i].r, nes_rgb[i][1] = base[i].g, nes_rgb[i][2] = base[i].b;
}

/* the game's last frame, as NES colour numbers: only while the game's
 * pixels are still there (the menus draw over the memory they live in) */
static void take_shot(void) {
    if (!shot) shot = frank_psram_malloc(256 * 240);
    const uint8_t *px = qnes_get_pixels();
    int n = 0;
    const int16_t *pal = qnes_get_palette(&n);
    if (!shot || !px || !pal) return;
    for (int y = 0; y < 240; y++)
        for (int x = 0; x < 256; x++) {
            int i = px[y * (NES_W + 16) + x];
            shot[y * 256 + x] = (uint8_t)(i < n ? pal[i] & 63 : 0x0F);
        }
    shot_palette();
}

static void slot_path(char *p, size_t n, int slot, const char *ext) {
    snprintf(p, n, "/nes/.save/%s.%d.%s", game_name, slot, ext);
}

static bool slot_thumb(int slot, uint8_t *thumb) {
    char p[200];
    FIL f;
    UINT got = 0;
    slot_path(p, sizeof p, slot, "sav");
    if (f_stat(p, NULL) != FR_OK) return false;
    slot_path(p, sizeof p, slot, "thm");
    if (f_open(&f, p, FA_READ) != FR_OK) {
        memset(thumb, 0x0F, THUMB_W * THUMB_H);   /* a state without a picture: black */
        return true;
    }
    f_read(&f, thumb, THUMB_W * THUMB_H, &got);
    f_close(&f);
    return true;
}

static bool save_slot(int slot) {
    char p[200];
    FIL f;
    f_mkdir("/nes/.save");
    slot_path(p, sizeof p, slot, "sav");
    if (f_open(&f, p, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return false;
    bool ok = qnes_save_state(&f) == 0;
    ok = f_close(&f) == FR_OK && ok;
    static uint8_t *thumb;   /* (15 KB: PSRAM) */
    if (!thumb) thumb = frank_psram_malloc(THUMB_W * THUMB_H);
    if (ok && shot && thumb) {
        ingame_make_thumb(shot, thumb);
        slot_path(p, sizeof p, slot, "thm");
        UINT put;
        if (f_open(&f, p, FA_WRITE | FA_CREATE_ALWAYS) == FR_OK) {
            f_write(&f, thumb, THUMB_W * THUMB_H, &put);
            f_close(&f);
        }
    }
    printf("state: saved slot %d: %s\n", slot, ok ? "ok" : "failed");
    return ok;
}

static bool load_slot(int slot) {
    char p[200];
    FIL f;
    slot_path(p, sizeof p, slot, "sav");
    if (f_open(&f, p, FA_READ) != FR_OK) return false;
    bool ok = qnes_load_state(&f, (long)f_size(&f)) == 0;
    f_close(&f);
    printf("state: loaded slot %d: %s\n", slot, ok ? "ok" : "failed");
    return ok;
}

/* ---- the settings screen's hooks ---- */

static bool aout_available(int aout) {
    static const int kind[AOUT_COUNT] = {FRANK_AUDIO_AUTO, FRANK_AUDIO_HDMI, FRANK_AUDIO_I2S, FRANK_AUDIO_PWM,
                                         FRANK_AUDIO_HAT, -1};
    return kind[aout] < 0 || frank_audio_available((frank_audio_out_t)kind[aout]);
}

/* not while a game's overrides are in force: they are its own */
static void save_settings(void) {
    if (!overrides_on) settings_save();
}

static int input_present(int in) {
    if (in >= IN_USB1 && in < IN_USB1 + IN_USB_PADS) return frank_input_pad_usb_id(in - IN_USB1) != 0;
    if (in == IN_KBD) return frank_input_keyboard() != FRANK_KBD_NONE;
    return -1;   /* a NES port cannot tell */
}

static void run_settings(void) {
    settings_ui_ctx_t c = {
        .board = FRANK_BOARD_ID, .version = FW_VERSION, .apply = apply_settings,
        .apply_audio_out = apply_audio_out, .aout_available = aout_available, .save = save_settings,
        .input_present = input_present, .psram_steps = speed_psram_steps(), .flash_steps = speed_flash_steps(),
        .cpu_fixed = speed_cpu_fixed(),
    };
    const uint8_t cpu = g_set.cpu, psram = g_set.psram, flash = g_set.flash;
    settings_ui_run(&c);
    /* new clocks: from a fresh start (speed_apply), the settings saved first */
    if (g_set.cpu != cpu || g_set.psram != psram || g_set.flash != flash) {
        settings_save();
        printf("clocks: changed, restarting\n");
        frank_reboot_clean(false);
    }
}

/* ---- console ---- */

static bool load_pending(void) { return pending_load[0] != 0; }

static void cmd_load(const char *a) {
    while (*a == ' ') a++;
    snprintf(pending_load, sizeof pending_load, "%s", a);
}

static void cmd_ls(const char *a) {
    while (*a == ' ') a++;
    FFDIR d;
    FILINFO fi;
    if (f_opendir(&d, *a ? a : "/nes") != FR_OK) {
        printf("ls: cannot open %s\n", *a ? a : "/nes");
        return;
    }
    while (f_readdir(&d, &fi) == FR_OK && fi.fname[0])
        printf("%s%s %lu\n", fi.fname, fi.fattrib & AM_DIR ? "/" : "", (unsigned long)fi.fsize);
    f_closedir(&d);
}

static void cmd_aout(const char *a) {
    while (*a == ' ') a++;
    int k = !strcmp(a, "hdmi") ? FRANK_AUDIO_HDMI : !strcmp(a, "i2s") ? FRANK_AUDIO_I2S
          : !strcmp(a, "pwm") ? FRANK_AUDIO_PWM : FRANK_AUDIO_AUTO;
    printf("aout: %s\n", nes_audio_switch(k) ? nes_audio_name() : "not on this board");
}

static void cmd_vol(const char *a) { nes_audio_set_volume(atoi(a)); }

static void cmd_ui(const char *a) {
    while (*a == ' ') a++;
    if (!strcmp(a, "card")) test_card = true;
}

static void cmd_stat(const char *a) {
    (void)a;
    printf("video %s, frame %lu; %s; emulated %lu frames, last %lu us, worst %lu us, %lu late; audio %s\n",
           frank_video_backend(), (unsigned long)nes_video_frames(), running ? "running" : "idle",
           (unsigned long)frames_run, (unsigned long)emu_us_last, (unsigned long)emu_us_max,
           (unsigned long)frames_late, nes_audio_name());
    emu_us_max = 0;
    nes_audio_report();
    frank_heap_report();
}

/* ~C ui card~: a 640x480 test card (every colour, gradients, single
 * pixels) until a button is pressed */
static void show_test_card(void) {
    test_card = false;
    nes_video_set_ui(true);
    static uint8_t pal[256][3];
    for (int i = 0; i < 64; i++) {
        uint8_t v = (uint8_t)(i * 255 / 63);
        pal[i][0] = pal[i][1] = pal[i][2] = v;                      /* grey */
        pal[64 + i][0] = v, pal[64 + i][1] = pal[64 + i][2] = 0;    /* red */
        pal[128 + i][1] = v, pal[128 + i][0] = pal[128 + i][2] = 0; /* green */
        pal[192 + i][2] = v, pal[192 + i][0] = pal[192 + i][1] = 0; /* blue */
    }
    uint8_t *fb = nes_video_arena();
    for (int y = 0; y < UI_H; y++)
        for (int x = 0; x < UI_W; x++) {
            uint8_t c;
            if (y < 240) c = (uint8_t)((y / 60) * 64 + x / 10);               /* four ramps */
            else if (y < 400) c = (uint8_t)(((y - 240) / 10) * 16 + x / 40);  /* 16x16 swatches */
            else if (x < 320) c = (x ^ y) & 1 ? 63 : 0;                       /* pixel checkerboard */
            else c = x & 1 ? 64 + 63 : 192 + 63;                              /* red/blue columns */
            fb[y * UI_W + x] = c;
        }
    nes_video_set_ui_palette((const uint8_t (*)[3])pal);
    ui_input_flush();
    while (!ui_input(NULL)) ui_hal_wait_vblank();
}

int main(void) {
    frank_init(FW_NAME, FW_VERSION);
    frank_crumb(STAGE_BOOT, 0);
    frank_console_add("load", cmd_load, "PATH: run a ROM from the card");
    frank_console_add("ls", cmd_ls, "[DIR]: list a directory (default /nes)");
    frank_console_add("stat", cmd_stat, "frame timing, video and audio");
    frank_console_add("vol", cmd_vol, "0..16: the volume");
    frank_console_add("aout", cmd_aout, "hdmi|i2s|pwm|auto: the sound output");
    frank_console_add("ui", cmd_ui, "card: the 640x480 test card");

    /* the settings first: the clocks they choose come before everything
     * that sets its dividers from clk_sys (the video, the sound) */
    FRESULT sd = frank_sd_mount();
    printf("sd: %s (%s)\n", sd == FR_OK ? "mounted" : "no card", frank_sd_driver());
    settings_load();
    frank_watchdog_start(4000);   /* a hang at the new clocks restarts, and speed_apply goes back */
    speed_apply();

    nes_video_init();
    nes_audio_init();
    nes_video_start();
    frank_input_init();
    qnes_set_tile_cache_buf(frank_psram_malloc(TILE_CACHE_BYTES), TILE_CACHE_BYTES);
    qnes_set_pixel_mem(nes_video_arena());
    romdb_init();
    apply_audio_out();

    frank_boot_ok();

    nes_video_set_ui(true);
    ui_init();
    if (g_set.welcome) {
        char clocks[48];
        speed_text(clocks, sizeof clocks);
        welcome_run(FRANK_BOARD_ID, FW_VERSION, clocks);
    }
    speed_boot_done();
    char path[300];
    for (;;) {
        frank_crumb(STAGE_MENU, 0);
        if (test_card) show_test_card();
        if (pending_load[0]) {
            snprintf(path, sizeof path, "%s", pending_load);
            pending_load[0] = 0;
        } else {
            nes_video_set_ui(true);
            browser_result_t r = browser_run(path, sizeof path, FRANK_BOARD_ID, FW_VERSION, load_pending);
            if (r == BROWSER_SETTINGS) run_settings();
            if (r != BROWSER_PLAY) continue;
        }
        settings_save();   /* where the browser was */
        if (!load_rom(path)) continue;

        /* the game, and its menu whenever it is asked for */
        bool quit = false;
        while (!quit) {
            if (play() == PLAY_LOADED) {
                snprintf(path, sizeof path, "%s", pending_load);
                pending_load[0] = 0;
                if (!load_rom(path)) break;
                continue;
            }
            frank_crumb(STAGE_MENU, 1);
            take_shot();
            nes_video_set_ui(true);
            ingame_ctx_t ic = {
                .shot = shot, .nes_rgb = (const uint8_t (*)[3])nes_rgb, .title = game_name,
                .slot_thumb = slot_thumb, .save = save_slot, .load = load_slot,
            };
            for (;;) {
                ic.crop = g_set.overscan == OVERSCAN_16 ? 16 : g_set.overscan == OVERSCAN_8 ? 8 : 0;
                ig_result_t r = ingame_menu(&ic);
                if (r == IG_SETTINGS) {
                    run_settings();
                    shot_palette();   /* the palette may have changed */
                    continue;
                }
                if (r == IG_RESET) qnes_reset(0);
                if (r == IG_QUIT) quit = true;
                break;
            }
        }
        qnes_close();
        running = false;
        overrides_end();   /* the settings as they were before this game */
    }
}

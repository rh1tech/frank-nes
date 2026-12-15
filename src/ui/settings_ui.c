/*
 * frank-nes — the settings screen (see settings_ui.h)
 *
 *   header    0..51    the logo
 *   title     52..91   SETTINGS
 *   left      16..195  the categories
 *   right     220..623 the category's items; under them the chosen item's help
 *   footer    428..479 the buttons
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "settings_ui.h"

#include <stdio.h>
#include <string.h>

#include "app/settings.h"
#include "browser_view.h"
#include "padview.h"
#include "ui_core.h"

#define CAT_X 24     /* the texts start where the logo does; a chosen row reaches 10 beyond */
#define CAT_W 180
#define TOP_Y 104
#define CAT_H 34
#define ITEM_X 230
#define ITEM_W (640 - 24 - ITEM_X)
#define ITEM_H 34
#define HELP_Y 398
#define BODY_RECT 0, BV_HEADER_H, 640, UI_FOOTER_Y - BV_HEADER_H

typedef enum { IT_CHOICE, IT_RANGE, IT_ACTION, IT_INFO } it_kind_t;
enum { ACT_NONE, ACT_MAPPING, ACT_RESET };

typedef struct {
    const char *label;
    it_kind_t kind;
    uint8_t *val;
    int count;                       /* choices, or the range's top */
    const char *const *names;
    const char *help;
    int action;
    int input;                       /* IN_*: a dot while it is connected; -1 */
} item_t;

static const char *const sprite_names[2] = {"No limit", "8 per line"};
static const char *const onoff_names[2] = {"Off", "On"};
static const char *const shown_names[2] = {"Hidden", "Shown"};

static item_t picture[] = {
    {"Palette", IT_CHOICE, &g_set.palette, PAL_COUNT, set_palette_names,
     "The NES's colours as a palette shows them. Custom: /nes/palettes/custom.pal (64 colours, 192 bytes).",
     ACT_NONE, -1},
    {"Overscan", IT_CHOICE, &g_set.overscan, OVERSCAN_COUNT, set_overscan_names,
     "Hides the picture's edges, where many games draw stray pixels, as a TV did.", ACT_NONE, -1},
    {"Sprites", IT_CHOICE, &g_set.sprite_limit, 2, sprite_names,
     "8 per line flickers as the NES does; no limit shows every sprite at all times.", ACT_NONE, -1},
    {"Background", IT_CHOICE, &g_set.bg_layer, 2, shown_names,
     "Hidden: the sprites alone, for a look behind the scenery.", ACT_NONE, -1},
    {"CRT effect", IT_CHOICE, &g_set.crt, CRT_COUNT, set_crt_names,
     "A tube TV's look: dark lines between the picture's lines, and the grille's red, green and blue stripes.",
     ACT_NONE, -1},
    {"Scanlines", IT_RANGE, &g_set.crt_strength, 10, NULL, "How dark the lines between the picture's lines are.",
     ACT_NONE, -1},
};
static item_t sound[] = {
    {"Output", IT_CHOICE, &g_set.audio_out, AOUT_COUNT, set_aout_names,
     "Board: its own jack (picture as DVI, which every display shows). HDMI: in the cable. DEL at power-on: back to Board.",
     ACT_NONE, -1},
    {"Volume", IT_RANGE, &g_set.volume, 10, NULL, "The master volume.", ACT_NONE, -1},
    {"Tone", IT_CHOICE, &g_set.audio_eq, 6, set_eq_names,
     "The colour of the sound: as an NES, a Famicom, a TV speaker, flat, crisp or tinny.", ACT_NONE, -1},
    {"Softening", IT_RANGE, &g_set.lowpass, 10, NULL, "Takes the edge off the high notes.", ACT_NONE, -1},
};
#define CHANNEL_ITEM(ch, name, help) {name, IT_CHOICE, &g_set.channel[ch], 2, onoff_names, help, ACT_NONE, -1}
static item_t channels[] = {
    CHANNEL_ITEM(CH_PULSE1, "Pulse 1", "The first square wave: most melodies."),
    CHANNEL_ITEM(CH_PULSE2, "Pulse 2", "The second square wave: harmonies and effects."),
    CHANNEL_ITEM(CH_TRIANGLE, "Triangle", "The triangle wave: bass lines."),
    CHANNEL_ITEM(CH_NOISE, "Noise", "The noise: drums and explosions."),
    CHANNEL_ITEM(CH_DMC, "Samples (DMC)", "The sample channel: voices, drums some games play as recordings."),
    {"Cartridge sound", IT_CHOICE, &g_set.expansion, 2, onoff_names,
     "The extra sound chip of some cartridges: VRC6, VRC7, MMC5, Namco 163, Sunsoft 5B.", ACT_NONE, -1},
};
#define INPUT_ITEM(in, help) \
    {NULL, IT_CHOICE, &g_set.player[in], PLAYER_COUNT, set_player_names, help, ACT_NONE, in}
static item_t controls[] = {
    INPUT_ITEM(IN_NES1, "The pad in the first NES port plays as this player."),
    INPUT_ITEM(IN_NES2, "The pad in the second NES port plays as this player."),
    INPUT_ITEM(IN_USB1, "The USB pad plugged in first plays as this player. A dot: it is there now."),
    INPUT_ITEM(IN_USB2, "The USB pad plugged in second plays as this player. A dot: it is there now."),
    INPUT_ITEM(IN_KBD, "The keyboard plays as this player. A dot: one is there now."),
    {"Turbo A", IT_CHOICE, &g_set.turbo_a, TURBO_COUNT, set_turbo_names,
     "How fast Turbo A presses A while it is held. Off: it is A, held.", ACT_NONE, -1},
    {"Turbo B", IT_CHOICE, &g_set.turbo_b, TURBO_COUNT, set_turbo_names,
     "How fast Turbo B presses B while it is held. Off: it is B, held.", ACT_NONE, -1},
    {"Button mapping", IT_ACTION, NULL, 0, NULL,
     "Which button of each pad and which key does what: shown on a pad, changed by pressing.",
     ACT_MAPPING, -1},
};
#define CLOCK_HELP " From the next start (on leaving Settings). A start that fails drops to the safe clock."
static item_t system_items[] = {
    {"CPU clock", IT_CHOICE, &g_set.cpu, CPU_COUNT, set_cpu_names, "The processor's speed." CLOCK_HELP, ACT_NONE, -1},
    {"PSRAM clock", IT_CHOICE, &g_set.psram, PSRAM_STEPS, set_psram_names,
     "At most: the games' memory." CLOCK_HELP, ACT_NONE, -1},
    {"Flash clock", IT_CHOICE, &g_set.flash, FLASH_STEPS, set_flash_names,
     "At most: the firmware's memory." CLOCK_HELP, ACT_NONE, -1},
    {"Region", IT_CHOICE, &g_set.region, REGION_COUNT, set_region_names,
     "NTSC: American and Japanese games at 60 Hz. Dendy: European games at 50 Hz. From the next game on.", ACT_NONE, -1},
    {"Welcome screen", IT_CHOICE, &g_set.welcome, 2, onoff_names, "The animated title when the board starts.", ACT_NONE, -1},
    {"Reset all settings", IT_ACTION, NULL, 0, NULL, "Every setting back as it came, button mapping too.",
     ACT_RESET, -1},
    {"Version", IT_INFO, NULL, 0, NULL, "frank-nes, the NES emulator of the FRANK boards. rh1.tech", ACT_NONE, -1},
};

static const struct {
    const char *name;
    item_t *items;
    int n;
} cats[] = {
#define ITEMS(a) a, (int)(sizeof a / sizeof a[0])
    {"Picture", ITEMS(picture)},
    {"Sound", ITEMS(sound)},
    {"Channels", ITEMS(channels)},
    {"Controls", ITEMS(controls)},
    {"System", ITEMS(system_items)},
};
#define N_CATS 5

static const settings_ui_ctx_t *ctx;
static int cat, item;
static bool focus_items;
static bool reset_armed;

/* ---- drawing ---- */

static void draw_value(const item_t *it, int y, bool chosen) {
    const int rx = ITEM_X + ITEM_W;
    uint8_t ramp = chosen && focus_items ? RAMP_ONSEL : RAMP_TEXT;
    char buf[48];
    switch (it->kind) {
    case IT_CHOICE: {
        const char *v = it->names[*it->val < it->count ? *it->val : 0];
        if (it->val == &g_set.audio_out && ctx->aout_available && !ctx->aout_available(*it->val)) v = "Not on this board";
        if (chosen) {   /* the arrows say it can change: ◀ value ▶ */
            int aw = text_width(&font_bold, "\xE2\x96\xB6", -1);
            text_draw(&font_bold, rx - aw, y + 22, "\xE2\x96\xB6", ramp);
            int x = rx - aw - 10 - text_width(&font_bold, v, -1);
            text_draw(&font_bold, x, y + 22, v, ramp);
            text_draw(&font_bold, x - 10 - aw, y + 22, "\xE2\x97\x80", ramp);
        } else {
            text_draw(&font_bold, rx - text_width(&font_bold, v, -1), y + 22, v, ramp);
        }
        break;
    }
    case IT_RANGE: {
        /* a bar of segments: the NES volume meter */
        const int seg = 12, gap = 3, n = it->count;
        int x = rx - n * (seg + gap) + gap;
        for (int i = 0; i < n; i++) {
            bool on = i < *it->val;
            uint8_t c = on ? (chosen && focus_items ? C_WHITE : C_RED) : (chosen && focus_items ? C_RED_DARK : C_DIVIDER);
            gfx_fill(x + i * (seg + gap), y + 11, seg, 12, c);
        }
        snprintf(buf, sizeof buf, "%d", *it->val);
        text_draw(&font_bold, x - 12 - text_width(&font_bold, buf, -1), y + 22, buf, ramp);
        break;
    }
    case IT_ACTION:
        if (it->action == ACT_RESET && reset_armed) {
            const char *again = ui_hal_kbd_hints() ? "Press Enter again" : "Press A again";
            text_draw(&font_bold, rx - text_width(&font_bold, again, -1), y + 22, again, ramp);
        } else {
            text_draw(&font_bold, rx - text_width(&font_bold, "\xE2\x96\xB6", -1), y + 22, "\xE2\x96\xB6", ramp);
        }
        break;
    case IT_INFO:
        snprintf(buf, sizeof buf, "v%s  \xC2\xB7  %s", ctx->version, ctx->board);
        text_draw(&font_bold, rx - text_width(&font_bold, buf, -1), y + 22, buf, RAMP_MUTED);
        break;
    }
}

static void draw_body(void) {
    gfx_target(ui_back);
    ui_back_restore(BODY_RECT);
    /* the title */
    static const uint8_t red_rows[PIX_H] = {RAMP_ACCENT + 15, RAMP_ACCENT + 15, RAMP_ACCENT + 15,
                                            RAMP_ACCENT + 14, RAMP_ACCENT + 13, RAMP_ACCENT + 12,
                                            RAMP_ACCENT + 11};
    pix_draw(BV_LOGO_X, 68, "SETTINGS", 2, 0, red_rows, C_BLACK);

    /* the categories */
    for (int i = 0; i < N_CATS; i++) {
        int y = TOP_Y + i * CAT_H;
        uint8_t ramp = RAMP_TEXT;
        if (i == cat) {
            gfx_round_rect(CAT_X - 10, y, CAT_W, CAT_H - 4, 8, focus_items ? RAMP_CARD : RAMP_ACCENT);
            ramp = focus_items ? RAMP_ONCARD : RAMP_ONSEL;
        }
        text_draw(&font_bold, CAT_X, y + 20, cats[i].name, ramp);
    }
    gfx_fill(ITEM_X - 24, TOP_Y, 1, N_CATS * CAT_H + 140, C_DIVIDER);

    /* the items */
    for (int i = 0; i < cats[cat].n; i++) {
        const item_t *it = &cats[cat].items[i];
        int y = TOP_Y + i * ITEM_H;
        bool chosen = focus_items && i == item;
        if (chosen) gfx_round_rect(ITEM_X - 10, y, ITEM_W + 20, ITEM_H - 4, 8, RAMP_ACCENT);
        const char *label = it->label ? it->label : set_input_names[it->input];
        int lx = text_draw(&font_body, ITEM_X, y + 20, label, chosen ? RAMP_ONSEL : RAMP_TEXT);
        if (it->input >= 0 && ctx->input_present && ctx->input_present(it->input) > 0)
            text_draw(&font_bold, lx + 6, y + 20, "\xE2\x80\xA2", chosen ? RAMP_ONSEL : RAMP_ACCENT);   /* • */
        draw_value(it, y - 2, chosen);
    }

    /* what the chosen item does */
    const item_t *it = &cats[cat].items[focus_items ? item : 0];
    if (focus_items) text_draw_wrap(&font_small, ITEM_X, HELP_Y, ITEM_W, 17, 2, it->help, RAMP_MUTED, true);

    /* the footer */
    ui_back_restore(BV_FOOTER_RECT);
    int x = 24, fy = UI_FOOTER_Y + 13;
    if (focus_items) {
        x = ui_hint(x, fy, UI_BTN_LEFT | UI_BTN_RIGHT, "Change");
        x = ui_hint(x, fy, UI_BTN_B, "Categories");
    } else {
        x = ui_hint(x, fy, UI_BTN_A, "Open");
        x = ui_hint(x, fy, UI_BTN_B, "Done");
    }
    (void)x;
    gfx_target(NULL);
}

static void show(void) {
    draw_body();
    ui_hal_wait_vblank();
    ui_copy_rect(BODY_RECT);
    ui_copy_rect(BV_FOOTER_RECT);
}

/* ---- changing ---- */

static void changed(const item_t *it) {
    if (it->val == &g_set.audio_out && ctx->apply_audio_out) ctx->apply_audio_out();
    if (ctx->apply) ctx->apply();
}

static void step(const item_t *it, int d) {
    if (it->val == &g_set.cpu && ctx->cpu_fixed) return;
    if (it->kind == IT_CHOICE) {
        int v = *it->val + d;
        if (v < 0) v = it->count - 1;
        if (v >= it->count) v = 0;
        /* an output the board does not have is stepped over */
        if (it->val == &g_set.audio_out && ctx->aout_available)
            for (int k = 0; k < it->count && !ctx->aout_available(v); k++) v = (v + d + it->count) % it->count;
        *it->val = (uint8_t)v;
    } else if (it->kind == IT_RANGE) {
        int v = *it->val + d;
        if (v < 0) v = 0;
        if (v > it->count) v = it->count;
        *it->val = (uint8_t)v;
    } else {
        return;
    }
    changed(it);
}

void settings_ui_run(const settings_ui_ctx_t *c) {
    ctx = c;
    /* the memory clocks up to the board's own top speeds */
    for (unsigned i = 0; i < sizeof system_items / sizeof system_items[0]; i++) {
        if (system_items[i].val == &g_set.psram && c->psram_steps) system_items[i].count = c->psram_steps;
        if (system_items[i].val == &g_set.flash && c->flash_steps) system_items[i].count = c->flash_steps;
    }
    focus_items = false;
    reset_armed = false;
    item = 0;

    theme_load_palette();
    gfx_target(ui_bg);
    bv_draw_page(c->board, c->version);
    gfx_fill(0, BV_HEADER_H, GFX_W, UI_FOOTER_Y - BV_HEADER_H, C_BG);   /* no panel divider here */
    gfx_target(NULL);
    memcpy(ui_back, ui_bg, GFX_W * GFX_H);
    draw_body();
    ui_show(0);
    ui_present();
    ui_fade_in(12);
    ui_input_flush();

    for (;;) {
        uint32_t in = ui_input(NULL);
        if (!in) {
            if (ui_hints_stale()) {
                draw_body();
                ui_present();
            }
            ui_hal_wait_vblank();
            continue;
        }
        const item_t *it = &cats[cat].items[item];
        if (!focus_items) {
            if (in & UI_BTN_UP) cat = (cat + N_CATS - 1) % N_CATS;
            if (in & UI_BTN_DOWN) cat = (cat + 1) % N_CATS;
            if (in & (UI_BTN_A | UI_BTN_RIGHT)) focus_items = true, item = 0;
            if (in & (UI_BTN_B | UI_BTN_START | UI_BTN_MENU)) break;
        } else {
            if (in & (UI_BTN_UP | UI_BTN_DOWN)) reset_armed = false;
            if (in & UI_BTN_UP) item = (item + cats[cat].n - 1) % cats[cat].n;
            if (in & UI_BTN_DOWN) item = (item + 1) % cats[cat].n;
            if (in & UI_BTN_LEFT) step(it, -1);
            if (in & UI_BTN_RIGHT) step(it, +1);
            if (in & UI_BTN_A) {
                if (it->kind == IT_CHOICE) step(it, +1);
                if (it->kind == IT_ACTION && it->action == ACT_MAPPING) {
                    ui_fade_out(8);
                    padview_run(c->board, c->version);
                    /* back: this screen again */
                    theme_load_palette();
                    memcpy(ui_back, ui_bg, GFX_W * GFX_H);
                    draw_body();
                    ui_present();
                    ui_fade_in(8);
                    ui_input_flush();
                    continue;
                }
                if (it->kind == IT_ACTION && it->action == ACT_RESET) {
                    if (reset_armed) {
                        settings_defaults();
                        if (ctx->apply_audio_out) ctx->apply_audio_out();
                        if (ctx->apply) ctx->apply();
                        reset_armed = false;
                    } else {
                        reset_armed = true;
                    }
                }
            }
            if (in & (UI_BTN_B | UI_BTN_START | UI_BTN_MENU)) focus_items = false, reset_armed = false;
        }
        show();
    }
    if (ctx->save) ctx->save();
    ui_fade_out(10);
}

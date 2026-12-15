/*
 * frank-nes — the settings file: key = value lines. Unknown keys are
 * skipped, so files of older or newer versions (murmnes's too) load.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ff.h"
#include "settings.h"

static const char *const pad_bit_names[] = {"up", "down", "left", "right", "south", "east", "west", "north",
                                            "l1", "r1", "l2", "r2", "start", "select", "l3", "r3", "home"};
#define PAD_BITS (int)(sizeof pad_bit_names / sizeof pad_bit_names[0])
static const char *const dev_keys[DEV_COUNT] = {"map_pad", "map_usb", "map_kbd"};

static int find(const char *v, const char *const *names, int n) {
    for (int i = 0; i < n; i++)
        if (!strcasecmp(v, names[i])) return i;
    return -1;
}

/* "1"/"on"/"yes" */
static int boolean(const char *v) { return !strcmp(v, "1") || !strcasecmp(v, "on") || !strcasecmp(v, "yes"); }

/* "10", "15", "30" a second, else off */
static uint8_t turbo(const char *v) {
    int n = atoi(v);
    return n == 10 ? TURBO_10 : n == 15 ? TURBO_15 : n == 30 ? TURBO_30 : TURBO_OFF;
}
static const int turbo_hz[TURBO_COUNT] = {0, 10, 15, 30};

/* the fastest step not above mhz (the slowest if none) */
static uint8_t step_of(int mhz, const uint16_t *steps, int n) {
    uint8_t s = 0;
    for (int i = 0; i < n; i++)
        if (steps[i] <= mhz) s = (uint8_t)i;
    return s;
}

static uint8_t clamp(int v, int max) { return (uint8_t)(v < 0 ? 0 : v > max ? max : v); }

static void parse_map(int dev, char *v) {
    char *save = NULL;
    int i = 0;
    for (char *t = strtok_r(v, ",", &save); t && i < MAP_COUNT; t = strtok_r(NULL, ",", &save), i++) {
        while (*t == ' ') t++;
        if (!strcmp(t, "-")) {
            g_set.map[dev][i] = MAP_NONE;
        } else if (dev == DEV_KBD) {
            g_set.map[dev][i] = (uint8_t)strtoul(t, NULL, 16);
        } else {
            int b = find(t, pad_bit_names, PAD_BITS);
            if (b >= 0) g_set.map[dev][i] = (uint8_t)b;
        }
    }
}

static bool apply(const char *k, char *v) {
    int i;
    if (!strcmp(k, "palette")) {
        if ((i = find(v, set_palette_names, PAL_COUNT)) >= 0) g_set.palette = (uint8_t)i;
    } else if (!strcmp(k, "overscan")) {
        g_set.overscan = !strcmp(v, "16") ? OVERSCAN_16 : !strcmp(v, "8") ? OVERSCAN_8 : OVERSCAN_OFF;
    } else if (!strcmp(k, "sprite_limit")) {
        g_set.sprite_limit = (uint8_t)boolean(v);
    } else if (!strcmp(k, "crt")) {
        if ((i = find(v, set_crt_names, CRT_COUNT)) >= 0) g_set.crt = (uint8_t)i;
    } else if (!strcmp(k, "crt_strength")) {
        i = atoi(v);
        g_set.crt_strength = (uint8_t)(i < 0 ? 0 : i > 10 ? 10 : i);
    } else if (!strcmp(k, "audio")) {
        if ((i = find(v, set_aout_names, AOUT_COUNT)) >= 0) g_set.audio_out = (uint8_t)i;
        else if (!strcmp(v, "disabled")) g_set.audio_out = AOUT_OFF;
        else if (!strcasecmp(v, "auto")) g_set.audio_out = AOUT_AUTO;
    } else if (!strcmp(k, "volume")) {
        g_set.volume = clamp(atoi(v) / 10, 10);   /* 0..100 in the file, as murmnes had it */
    } else if (!strcmp(k, "audio_eq")) {
        if ((i = find(v, set_eq_names, 6)) >= 0) g_set.audio_eq = (uint8_t)i;
    } else if (!strcmp(k, "lowpass")) {
        g_set.lowpass = clamp(atoi(v), 10);
    } else if (!strcmp(k, "bg_disabled")) {   /* murmnes's */
        g_set.bg_layer = (uint8_t)!boolean(v);
    } else if (!strcmp(k, "chan_mute")) {      /* murmnes's: a bit a channel muted */
        unsigned m = (unsigned)strtoul(v, NULL, 16);
        for (i = 0; i < CH_COUNT; i++) g_set.channel[i] = !(m >> i & 1);
    } else if (!strcmp(k, "expansion_muted")) {
        g_set.expansion = (uint8_t)!boolean(v);
    } else if (!strcmp(k, "mode") || !strcmp(k, "region")) {
        g_set.region = !strcasecmp(v, "dendy") || !strcmp(v, "1") ? REGION_DENDY : REGION_NTSC;
    } else if (!strcmp(k, "cpu_mhz")) {
        g_set.cpu = step_of(atoi(v), set_cpu_mhz, CPU_COUNT);
    } else if (!strcmp(k, "psram_mhz")) {
        g_set.psram = step_of(atoi(v), set_psram_mhz, PSRAM_STEPS);
    } else if (!strcmp(k, "flash_mhz")) {
        g_set.flash = step_of(atoi(v), set_flash_mhz, FLASH_STEPS);
    } else if (!strcmp(k, "welcome")) {
        g_set.welcome = (uint8_t)boolean(v);
    } else if (!strcmp(k, "turbo_rate")) {   /* an earlier frank-nes: both */
        g_set.turbo_a = g_set.turbo_b = turbo(v);
    } else if (!strcmp(k, "turbo_a")) {
        g_set.turbo_a = turbo(v);
    } else if (!strcmp(k, "turbo_b")) {
        g_set.turbo_b = turbo(v);
    } else if (!strcmp(k, "browser_path")) {
        snprintf(g_set.last_dir, sizeof g_set.last_dir, "%s", v);
    } else if (!strcmp(k, "browser_file")) {
        snprintf(g_set.last_file, sizeof g_set.last_file, "%s", v);
    } else {
        for (int d = 0; d < DEV_COUNT; d++)
            if (!strcmp(k, dev_keys[d])) {
                parse_map(d, v);
                return true;
            }
        for (int in = 0; in < IN_COUNT; in++)
            if (!strcmp(k, set_input_keys[in])) {
                g_set.player[in] = clamp(atoi(v), PLAYER_COUNT - 1);
                return true;
            }
        return false;
    }
    return true;
}

bool settings_apply_line(char *line) {
    char *eq = strchr(line, '=');
    if (!eq || line[0] == '#' || line[0] == ';') return false;
    char *k = line, *v = eq + 1;
    *eq = 0;
    while (*k == ' ' || *k == '\t') k++;
    for (char *e = eq - 1; e >= k && (*e == ' ' || *e == '\t'); e--) *e = 0;
    while (*v == ' ' || *v == '\t') v++;
    for (char *e = v + strlen(v) - 1; e >= v && (*e == '\n' || *e == '\r' || *e == ' '); e--) *e = 0;
    return apply(k, v);
}

void settings_load(void) {
    settings_defaults();
    FIL f;
    if (f_open(&f, SETTINGS_PATH, FA_READ) != FR_OK) return;
    char line[384];
    while (f_gets(line, sizeof line, &f)) settings_apply_line(line);
    f_close(&f);
}

bool settings_save(void) {
    f_mkdir("/nes");
    FIL f;
    if (f_open(&f, SETTINGS_PATH, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return false;
    f_printf(&f, "# frank-nes settings\n");
    f_printf(&f, "palette = %s\n", set_palette_names[g_set.palette]);
    f_printf(&f, "overscan = %s\n", g_set.overscan == OVERSCAN_16 ? "16" : g_set.overscan == OVERSCAN_8 ? "8" : "0");
    f_printf(&f, "sprite_limit = %s\n", g_set.sprite_limit ? "on" : "off");
    f_printf(&f, "crt = %s\n", set_crt_names[g_set.crt]);
    f_printf(&f, "crt_strength = %d\n", g_set.crt_strength);
    f_printf(&f, "audio = %s\n", set_aout_names[g_set.audio_out]);
    f_printf(&f, "volume = %d\n", g_set.volume * 10);
    f_printf(&f, "audio_eq = %s\n", set_eq_names[g_set.audio_eq]);
    f_printf(&f, "lowpass = %d\n", g_set.lowpass);
    f_printf(&f, "mode = %s\n", g_set.region == REGION_DENDY ? "dendy" : "nes");
    f_printf(&f, "welcome = %s\n", g_set.welcome ? "on" : "off");
    f_printf(&f, "cpu_mhz = %d\npsram_mhz = %d\nflash_mhz = %d\n", set_cpu_mhz[g_set.cpu], set_psram_mhz[g_set.psram],
             set_flash_mhz[g_set.flash]);
    f_printf(&f, "turbo_a = %d\nturbo_b = %d\n", turbo_hz[g_set.turbo_a], turbo_hz[g_set.turbo_b]);
    f_printf(&f, "bg_disabled = %s\n", g_set.bg_layer ? "off" : "on");
    unsigned mute = 0;
    for (int i = 0; i < CH_COUNT; i++) mute |= (unsigned)!g_set.channel[i] << i;
    f_printf(&f, "chan_mute = %02x\nexpansion_muted = %s\n", mute, g_set.expansion ? "off" : "on");
    for (int in = 0; in < IN_COUNT; in++) f_printf(&f, "%s = %d\n", set_input_keys[in], g_set.player[in]);
    for (int d = 0; d < DEV_COUNT; d++) {
        char line[160] = "";
        for (int i = 0; i < MAP_COUNT; i++) {
            uint8_t m = g_set.map[d][i];
            char t[8];
            if (m == MAP_NONE) snprintf(t, sizeof t, "-");
            else if (d == DEV_KBD) snprintf(t, sizeof t, "%02x", m);
            else snprintf(t, sizeof t, "%s", m < PAD_BITS ? pad_bit_names[m] : "-");
            snprintf(line + strlen(line), sizeof line - strlen(line), "%s%s", i ? "," : "", t);
        }
        f_printf(&f, "%s = %s\n", dev_keys[d], line);
    }
    f_printf(&f, "browser_path = %s\nbrowser_file = %s\n", g_set.last_dir, g_set.last_file);
    bool ok = f_close(&f) == FR_OK;
    return ok;
}

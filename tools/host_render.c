/*
 * frank-nes — the menu screens rendered on the desktop, through the same
 * drawing code as the firmware, to PPM files (tools/host_render.sh makes
 * PNGs of them).
 *
 *   host_render OUT_DIR [COVER.555 [DESCR.txt]]
 *
 * FN_PIO=1 shows the colours of the PIO output (the DC-balanced levels)
 * instead of the HSTX's (5 bits a channel).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "art.h"
#include "browser_view.h"
#include "ui_core.h"
#include "ui_demo.h"
#include "app/settings.h"
#include "padview.h"
#include "settings_ui.h"
#include "welcome.h"

/* ---- ui_hal on the desktop ---- */

static uint8_t fb[UI_SCREEN_W * UI_SCREEN_H];
static uint32_t pal_shown[256];
static uint32_t ms;
static int pio;
static const char *out_dir;

/* a scripted run: buttons held over frames, the screen saved at others */
typedef struct {
    int frame;
    uint32_t buttons;   /* held from this frame on */
    const char *dump;   /* or the screen saved as this */
} step_t;
static const step_t *script;
static int frame;
static uint32_t held_now;
static void write_ppm(const char *dir, const char *name);

uint8_t *ui_hal_fb(void) { return fb; }
void ui_hal_wait_vblank(void) {
    ms += 16;
    frame++;
    for (const step_t *st = script; st && st->frame >= 0; st++) {
        if (st->frame != frame) continue;
        if (st->dump) write_ppm(out_dir, st->dump);
        else held_now = st->buttons;
    }
}
void ui_hal_palette(const uint32_t *rgb) { memcpy(pal_shown, rgb, sizeof pal_shown); }
void *ui_hal_alloc(size_t n) { return calloc(1, n); }
uint32_t ui_hal_ms(void) { return ms; }
uint32_t ui_hal_buttons(void) { return held_now; }
bool ui_hal_kbd_hints(void) { return getenv("KBD") != NULL; }
bool ui_hal_text_crisp(void) { return getenv("COMPOSITE") != NULL; }
int ui_hal_char(void) { return 0; }
void ui_hal_audio(const int16_t *s, int n) { (void)s, (void)n; }
uint32_t ui_hal_pad_raw(int dev, int port) { (void)dev, (void)port; return 0; }
bool ui_hal_key_held(uint8_t key) { (void)key; return false; }
int ui_hal_key_pressed(void) { return 0; }

uint32_t ui_hal_quantize(uint32_t c) {
    uint32_t out = 0;
    for (int sh = 0; sh <= 16; sh += 8) {
        int v = (c >> sh) & 255;
        v = pio ? ui_balanced_level(v) : (v >> 3) * 255 / 31;
        out |= (uint32_t)v << sh;
    }
    return out;
}

static void write_ppm(const char *dir, const char *name) {
    char path[512];
    snprintf(path, sizeof path, "%s/%s.ppm", dir, name);
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); exit(1); }
    fprintf(f, "P6\n%d %d\n255\n", UI_SCREEN_W, UI_SCREEN_H);
    for (int i = 0; i < UI_SCREEN_W * UI_SCREEN_H; i++) {
        uint32_t c = ui_hal_quantize(pal_shown[fb[i]]);
        uint8_t rgb[3] = {(uint8_t)(c >> 16), (uint8_t)(c >> 8), (uint8_t)c};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

/* ---- sample data ---- */

static void *slurp(const char *path, long *n) {
    FILE *f = path ? fopen(path, "rb") : NULL;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *p = malloc((size_t)*n + 1);
    if (fread(p, 1, (size_t)*n, f) != (size_t)*n) *n = 0;
    p[*n] = 0;
    fclose(f);
    return p;
}

int main(int argc, char **argv) {
    const char *out = argc > 1 ? argv[1] : ".";
    pio = getenv("FN_PIO") && atoi(getenv("FN_PIO"));
    ui_init();
    theme_load_palette();

    static art_t art;
    long n = 0;
    uint8_t *c555 = slurp(argc > 2 ? argv[2] : NULL, &n);
    bool have_art = c555 && n > 4 &&
        art_make(&art, (const uint16_t *)(c555 + 4), c555[0] | c555[1] << 8, c555[2] | c555[3] << 8,
                 BV_ART_W, BV_ART_H, ART_COLORS);
    char *xml = slurp(argc > 3 ? argv[3] : NULL, &n);

    ui_demo_browser(have_art ? &art : NULL, xml, 7);
    write_ppm(out, pio ? "browser_pio" : "browser");
    ui_demo_browser(NULL, NULL, 4);
    write_ppm(out, pio ? "browser_noart_pio" : "browser_noart");
    if (pio) return 0;

    /* the settings: the categories, Sound's items, then out */
    out_dir = out;
    settings_defaults();
    static const step_t set_script[] = {
        {40, 0, "settings"},
        {42, UI_BTN_DOWN, NULL}, {44, 0, NULL},
        {46, UI_BTN_A, NULL}, {48, 0, NULL},
        {50, UI_BTN_DOWN, NULL}, {52, 0, NULL},
        {70, 0, "settings_sound"},
        {72, UI_BTN_B, NULL}, {74, 0, NULL},
        {76, UI_BTN_B, NULL}, {78, 0, NULL},
        {-1, 0, NULL},
    };
    script = set_script, frame = 0;
    settings_ui_ctx_t sc = {.board = "M2", .version = "0.01"};
    settings_ui_run(&sc);

    /* the button mapping: the NES pad, the keyboard's */
    static const step_t pad_script[] = {
        {30, 0, "controls"},
        {31, UI_BTN_DOWN, NULL}, {32, 0, NULL}, {33, UI_BTN_DOWN, NULL}, {34, 0, NULL},
        {36, 0, "controls_select"},
        {37, UI_BTN_DOWN, NULL}, {38, 0, NULL}, {39, UI_BTN_DOWN, NULL}, {40, 0, NULL},
        {42, 0, "controls_up"},
        {43, UI_BTN_DOWN, NULL}, {44, 0, NULL}, {45, UI_BTN_DOWN, NULL}, {46, 0, NULL},
        {47, UI_BTN_DOWN, NULL}, {48, 0, NULL}, {49, UI_BTN_DOWN, NULL}, {50, 0, NULL},
        {52, 0, "controls_turbo"},
        {53, UI_BTN_RIGHT, NULL}, {54, 0, NULL},
        {56, UI_BTN_RIGHT, NULL}, {58, 0, NULL},
        {70, 0, "controls_kbd"},
        {72, UI_BTN_B, NULL}, {74, 0, NULL},
        {-1, 0, NULL},
    };
    script = pad_script, frame = 0;
    padview_run("M2", "0.01");

    /* the welcome screen, its letters landing and landed */
    static const step_t wel_script[] = {{30, 0, "welcome_drop"}, {140, 0, "welcome"}, {150, UI_BTN_A, NULL},
                                        {-1, 0, NULL}};
    script = wel_script, frame = 0;
    welcome_run("M2", "0.01", "252 MHz / 63 MHz / 63 MHz");
    return 0;
}

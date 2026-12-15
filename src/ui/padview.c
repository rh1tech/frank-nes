/*
 * frank-nes — the button mapping (see padview.h)
 *
 *   title    52..99    CONTROLS, the device tabs
 *   pad      24..383   the NES pad, lit where pressed, the chosen button ringed
 *   list     408..623  the mapping: NES button, then the device's input
 *   footer   428..479
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "padview.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "app/settings.h"
#include "browser_view.h"
#include "art.h"
#include "padart.h"
#include "ui_core.h"

#define PAD_X 24
#define PAD_Y 120
#define PAD_W PADART_W
#define PAD_H PADART_H
#define LIST_X 420     /* the texts; a chosen row reaches 8 beyond */
#define LIST_W (640 - 24 - LIST_X)
#define LIST_Y 108
#define ROW_H 26
#define N_ROWS (MAP_COUNT + 1)   /* the buttons, then "Restore defaults" */
#define BODY_RECT 0, BV_HEADER_H, 640, UI_FOOTER_Y - BV_HEADER_H

static int dev, row;
static uint32_t lit;          /* MAP_* bits pressed now */
static int capture = -1;      /* the MAP_* waiting for its new input */
static uint32_t capture_until;
static bool capture_armed;    /* everything was let go since it began */

/* ---- names of the inputs ---- */

static const char *pad_input_name(int d, uint8_t m) {
    static const char *const nes[] = {"Up", "Down", "Left", "Right", "B", "A", "Y", "X", "L", "R", "L2", "R2",
                                      "Start", "Select", "L3", "R3", "Home"};
    static const char *const usb[] = {"Up", "Down", "Left", "Right", "B (bottom)", "A (right)",
                                      "Y (left)", "X (top)", "L", "R", "L2", "R2", "Start", "Select",
                                      "L3", "R3", "Home"};
    if (m >= sizeof nes / sizeof nes[0]) return "None";
    return d == DEV_USB ? usb[m] : nes[m];
}

static const char *key_name(uint8_t k, char *buf, size_t n) {
    static const struct { uint8_t k; const char *name; } named[] = {
        {0x28, "Enter"}, {0x29, "Esc"}, {0x2A, "Backspace"}, {0x2B, "Tab"}, {0x2C, "Space"},
        {0x4F, "Right"}, {0x50, "Left"}, {0x51, "Down"}, {0x52, "Up"}, {0xE0, "Left Ctrl"},
        {0xE1, "Left Shift"}, {0xE2, "Left Alt"}, {0xE4, "Right Ctrl"}, {0xE5, "Right Shift"},
        {0xE6, "Right Alt"}, {0x2D, "-"}, {0x2E, "="}, {0x2F, "["}, {0x30, "]"}, {0x33, ";"}, {0x34, "'"},
        {0x36, ","}, {0x37, "."}, {0x38, "/"},
    };
    if (k == MAP_NONE) return "None";
    if (k >= 0x04 && k <= 0x1D) snprintf(buf, n, "%c", 'A' + (k - 0x04));
    else if (k >= 0x1E && k <= 0x26) snprintf(buf, n, "%c", '1' + (k - 0x1E));
    else if (k == 0x27) snprintf(buf, n, "0");
    else if (k >= 0x3A && k <= 0x45) snprintf(buf, n, "F%d", k - 0x3A + 1);
    else {
        snprintf(buf, n, "Key %02X", k);
        for (unsigned i = 0; i < sizeof named / sizeof named[0]; i++)
            if (named[i].k == k) snprintf(buf, n, "%s", named[i].name);
    }
    return buf;
}

static const char *input_name(int d, uint8_t m, char *buf, size_t n) {
    return d == DEV_KBD ? key_name(m, buf, n) : pad_input_name(d, m);
}

/* ---- the pad: padart's picture, kept in PSRAM, its buttons drawn again as they change ---- */

static uint8_t *padbuf;
static int pad_sel = -1;      /* the glow's button drawn in padbuf */
static uint32_t pad_lit;      /* the lit buttons drawn in padbuf */
static float pad_k;           /* the glow's strength drawn in padbuf */
static int pad_q = -1;        /* the same in 12 steps */

static int sel_target(void) { return capture < 0 && row < MAP_COUNT ? row : -1; }

/* ---- the chosen button's glow: the picture's own colours mixed with the
 * yellow, pixel by pixel, then fitted to 24 palette entries (art.c's median
 * cut). Two sets of 24 take turns, so the screen never shows new pixels
 * with old colours: the new set's colours are in place from the vertical
 * blank before its pixels are copied in. The card and shadow ramps lend
 * them: this page has no shadows and no card-coloured buttons. ---- */

#define GLOW_SET 24
static const uint8_t glow_sets[2][GLOW_SET] = {
    {RAMP_CARD, RAMP_CARD + 1, RAMP_CARD + 2, RAMP_CARD + 3, RAMP_CARD + 4, RAMP_CARD + 5, RAMP_CARD + 6,
     RAMP_CARD + 7, RAMP_CARD + 8, RAMP_CARD + 9, RAMP_CARD + 10, RAMP_CARD + 11, RAMP_CARD + 12, RAMP_CARD + 13,
     RAMP_CARD + 14, RAMP_CARD + 15, RAMP_SHADOW, RAMP_SHADOW + 1, RAMP_SHADOW + 2, RAMP_SHADOW + 3,
     RAMP_SHADOW + 4, RAMP_SHADOW + 5, RAMP_SHADOW + 6, RAMP_SHADOW + 7},
    {RAMP_ONCARD, RAMP_ONCARD + 1, RAMP_ONCARD + 2, RAMP_ONCARD + 3, RAMP_ONCARD + 4, RAMP_ONCARD + 5,
     RAMP_ONCARD + 6, RAMP_ONCARD + 7, RAMP_ONCARD + 8, RAMP_ONCARD + 9, RAMP_ONCARD + 10, RAMP_ONCARD + 11,
     RAMP_ONCARD + 12, RAMP_ONCARD + 13, RAMP_ONCARD + 14, RAMP_ONCARD + 15, RAMP_SHADOW + 8, RAMP_SHADOW + 9,
     RAMP_SHADOW + 10, RAMP_SHADOW + 11, RAMP_SHADOW + 12, RAMP_SHADOW + 13, RAMP_SHADOW + 14, RAMP_SHADOW + 15},
};
#define GLOW_MAX (ART_MAX_W * ART_MAX_H)
static int glow_side;
static art_t *glow_art;     /* the fitted colours (PSRAM) */
static uint16_t *glow_px;   /* the mixed colours, RGB555, as art_make takes them */
static uint32_t *glow_at;   /* where each is in padbuf */

static uint16_t rgb555(uint32_t c) {
    return (uint16_t)(((c >> 19) & 31) << 10 | ((c >> 11) & 31) << 5 | ((c >> 3) & 31));
}

/* the glow of sel at breath k into padbuf's rectangle (already drawn plain) */
static void glow_compose(int sel, float k, int x, int y, int w, int h) {
    if (sel < 0) return;
    if (!glow_art) glow_art = ui_hal_alloc(sizeof *glow_art);
    if (!glow_px) glow_px = ui_hal_alloc(GLOW_MAX * sizeof *glow_px);
    if (!glow_at) glow_at = ui_hal_alloc(GLOW_MAX * sizeof *glow_at);
    if (!glow_art || !glow_px || !glow_at) return;
    const uint32_t yellow = pal_mix(0xE09800U, 0xFFF060U, (int)(k * 256));
    int n = 0;
    for (int py = y; py < y + h && py < PADART_H; py++)
        for (int px = x; px < x + w && px < PADART_W; px++) {
            float a = padart_glow_alpha(sel, px, py, k);
            if (a < 0.02f || n >= GLOW_MAX) continue;
            uint32_t at = (uint32_t)(py * PADART_W + px);
            glow_px[n] = rgb555(pal_mix(pal_master[padbuf[at]], yellow, (int)(a * 256)));
            glow_at[n++] = at;
        }
    if (!n) return;
    /* in rows of ART_MAX_W, the last one filled up with the first colour */
    int rows = (n + ART_MAX_W - 1) / ART_MAX_W;
    for (int i = n; i < rows * ART_MAX_W; i++) glow_px[i] = glow_px[0];
    if (!art_make(glow_art, glow_px, ART_MAX_W, rows, ART_MAX_W, rows, GLOW_SET)) return;
    glow_side ^= 1;
    for (int c = 0; c < glow_art->ncolors; c++) pal_set(glow_sets[glow_side][c], glow_art->pal[c]);
    for (int i = 0; i < n; i++) padbuf[glow_at[i]] = glow_sets[glow_side][glow_art->px[i]];
}

static void pad_update(void) {
    int sel = sel_target();
    uint32_t changed = lit ^ pad_lit;
    if (sel != pad_sel) {
        if (pad_sel >= 0) changed |= 1u << pad_sel;
        if (sel >= 0) changed |= 1u << sel;
    }
    if (sel >= 0 && (lit ^ pad_lit) >> sel & 1) changed |= 1u << sel;
    for (int t = 0; t < MAP_COUNT; t++) {
        if (!(changed >> t & 1)) continue;
        int x, y, w, h;
        padart_rect(t, &x, &y, &w, &h);
        padart_render(padbuf, lit, x, y, w, h);
        if (t == sel) glow_compose(sel, pad_k, x, y, w, h);
    }
    if (changed) pal_show();
    pad_lit = lit, pad_sel = sel;
}

/* the glow at breath k: the chosen button's box drawn again when it has
 * moved a step, into ui_back; its rectangle on the screen (false: nothing
 * changed). Its colours are staged for the next vertical blank. */
static bool glow_step(float k, int *rx, int *ry, int *rw, int *rh) {
    int q = (int)(k * 12 + 0.5f);
    if (q == pad_q || pad_sel < 0) return false;
    pad_q = q;
    pad_k = q / 12.0f;
    int x, y, w, h;
    padart_rect(pad_sel, &x, &y, &w, &h);
    padart_render(padbuf, pad_lit, x, y, w, h);
    glow_compose(pad_sel, pad_k, x, y, w, h);
    pal_show();
    gfx_target(ui_back);
    gfx_blit(PAD_X + x, PAD_Y + y, padbuf + y * PADART_W + x, w, h, PADART_W, 0, 1, 0, -1);
    gfx_clip(PAD_X + x, PAD_Y + y, PAD_X + x + w, PAD_Y + y + h);
    padart_labels(PAD_X, PAD_Y);   /* B and A sit under their boxes */
    gfx_noclip();
    gfx_target(NULL);
    *rx = PAD_X + x, *ry = PAD_Y + y, *rw = w, *rh = h;
    return true;
}

static void draw_pad(void) {
    pad_update();
    gfx_blit(PAD_X, PAD_Y, padbuf, PADART_W, PADART_H, PADART_W, 0, 1, 0, -1);
    padart_labels(PAD_X, PAD_Y);
}

/* ---- the list ---- */

static void draw_list(void) {
    char buf[24];
    for (int i = 0; i < N_ROWS; i++) {
        int y = LIST_Y + i * ROW_H;
        bool chosen = i == row;
        uint8_t ramp = chosen ? RAMP_ONSEL : RAMP_TEXT, dim = chosen ? RAMP_ONSEL : RAMP_MUTED;
        if (chosen) gfx_round_rect(LIST_X - 8, y, LIST_W + 16, ROW_H - 3, 7, RAMP_ACCENT);
        if (i == MAP_COUNT) {
            text_draw(&font_body, LIST_X, y + 17, "Restore defaults", ramp);
            continue;
        }
        text_draw(&font_bold, LIST_X, y + 17, set_map_names[i], ramp);
        const char *v = capture == i ? "Press\xE2\x80\xA6" : input_name(dev, g_set.map[dev][i], buf, sizeof buf);
        if (capture == i) dim = RAMP_ONSEL;
        text_draw(&font_body, LIST_X + LIST_W - text_width(&font_body, v, -1), y + 17, v, dim);
    }
}

static void draw_tabs(void) {
    static const char *const names[DEV_COUNT] = {"NES PAD", "USB PAD", "KEYBOARD"};
    int x = 220;
    for (int d = 0; d < DEV_COUNT; d++) {
        int w = text_width(&font_small, names[d], -1) + 22;
        if (d == dev) gfx_round_rect(x, 66, w, 24, 12, RAMP_ACCENT);
        else gfx_round_frame(x, 66, w, 24, 12, RAMP_MUTED);
        text_draw(&font_small, x + 11, 82, names[d], d == dev ? RAMP_ONSEL : RAMP_MUTED);
        x += w + 8;
    }
}

static void draw_body(void) {
    gfx_target(ui_back);
    ui_back_restore(BODY_RECT);
    static const uint8_t red_rows[PIX_H] = {RAMP_ACCENT + 15, RAMP_ACCENT + 15, RAMP_ACCENT + 15,
                                            RAMP_ACCENT + 14, RAMP_ACCENT + 13, RAMP_ACCENT + 12,
                                            RAMP_ACCENT + 11};
    pix_draw(BV_LOGO_X, 70, "CONTROLS", 2, 0, red_rows, C_BLACK);
    draw_tabs();
    draw_pad();
    draw_list();
    const char *hint;
    char buf[96];
    if (capture >= 0) {
        int left = (int)(capture_until - ui_hal_ms() + 999) / 1000;
        if (left < 0) left = 0;
        snprintf(buf, sizeof buf, "Press the new button for %s on the %s.  %d",
                 set_map_names[capture], dev == DEV_KBD ? "keyboard" : dev == DEV_USB ? "USB pad" : "NES pad", left);
        hint = buf;
    } else {
        hint = dev == DEV_KBD ? "Press keys to see what they do. A on a button, on the keyboard: choose its key."
                              : "Press buttons to see what they do. A on a button, on the pad to set up: choose its new one.";
    }
    text_draw_wrap(&font_small, PAD_X, PAD_Y + PAD_H + 34, PAD_W, 17, 3, hint, capture >= 0 ? RAMP_ACCENT : RAMP_MUTED, true);

    ui_back_restore(BV_FOOTER_RECT);
    int x = 24, fy = UI_FOOTER_Y + 13;
    x = ui_hint(x, fy, UI_BTN_A, "Change");
    /* (not a pill: the card ramps hold the glow's colours on this page) */
    text_level_max(10);
    x = text_draw(&font_small, x, fy + 18, "\xE2\x97\x80 \xE2\x96\xB6   Device", RAMP_CHROME) + 18;
    text_level_max(15);
    x = ui_hint(x, fy, UI_BTN_B, "Back");
    (void)x;
    gfx_target(NULL);
}

static void show(void) {
    draw_body();
    ui_hal_wait_vblank();
    ui_copy_rect(BODY_RECT);
    ui_copy_rect(BV_FOOTER_RECT);
}

/* ---- input ---- */

/* the MAP_* bits held on this device now */
static uint32_t lit_now(void) {
    uint32_t l = 0;
    uint32_t raw = dev == DEV_PAD ? ui_hal_pad_raw(DEV_PAD, 0) | ui_hal_pad_raw(DEV_PAD, 1) : ui_hal_pad_raw(dev, -1);
    for (int i = 0; i < MAP_COUNT; i++) {
        uint8_t m = g_set.map[dev][i];
        if (m == MAP_NONE) continue;
        if (dev == DEV_KBD ? ui_hal_key_held(m) : (raw >> m) & 1) l |= 1u << i;
    }
    return l;
}

/* the input pressed now on this device, if any (MAP_NONE: none) */
static uint8_t pressed_input(void) {
    (void)ui_hal_buttons();   /* polls the devices: ui_input() is not called while capturing */
    if (dev == DEV_KBD) {
        int k = ui_hal_key_pressed();
        return k ? (uint8_t)k : MAP_NONE;
    }
    uint32_t raw = dev == DEV_PAD ? ui_hal_pad_raw(DEV_PAD, 0) | ui_hal_pad_raw(DEV_PAD, 1) : ui_hal_pad_raw(dev, -1);
    if (!raw) {
        capture_armed = true;
        return MAP_NONE;
    }
    if (!capture_armed) return MAP_NONE;   /* the A that started it is still down */
    return (uint8_t)__builtin_ctz(raw);
}

/* the device whose A started a capture: that is the one set up, whichever
 * tab was showing (FRANK_PAD_EAST is bit 5; Enter and X are the keyboard's A) */
static int a_device(void) {
    if (ui_hal_pad_raw(DEV_USB, -1) >> 5 & 1) return DEV_USB;
    if ((ui_hal_pad_raw(DEV_PAD, 0) | ui_hal_pad_raw(DEV_PAD, 1)) >> 5 & 1) return DEV_PAD;
    if (ui_hal_key_held(0x28) || ui_hal_key_held(0x1B)) return DEV_KBD;
    return dev;
}

static void assign(int target, uint8_t m) {
    /* the input another button had goes to it: they swap */
    for (int i = 0; i < MAP_COUNT; i++)
        if (i != target && g_set.map[dev][i] == m) g_set.map[dev][i] = g_set.map[dev][target];
    g_set.map[dev][target] = m;
}

void padview_run(const char *board, const char *version) {
    row = 0;
    capture = -1;
    theme_load_palette();
    padart_palette();
    if (!padbuf) padbuf = ui_hal_alloc(PADART_W * PADART_H);
    lit = pad_lit = 0;
    pad_sel = sel_target();
    pad_k = 0, pad_q = 0;
    padart_render(padbuf, 0, 0, 0, PADART_W, PADART_H);
    if (pad_sel >= 0) {
        int x, y, w, h;
        padart_rect(pad_sel, &x, &y, &w, &h);
        glow_compose(pad_sel, pad_k, x, y, w, h);
    }
    gfx_target(ui_bg);
    bv_draw_page(board, version);
    gfx_fill(0, BV_HEADER_H, GFX_W, UI_FOOTER_Y - BV_HEADER_H, C_BG);
    gfx_target(NULL);
    memcpy(ui_back, ui_bg, GFX_W * GFX_H);
    lit = lit_now();
    draw_body();
    ui_show(0);
    ui_present();
    ui_fade_in(10);
    ui_input_flush();
    while (ui_hal_key_pressed()) {}

    uint32_t shown_secs = 0;
    for (int frame = 0;; frame++) {
        bool redraw = false;
        /* the chosen button's glow breathes: 1.2 s a breath */
        float k = 0.5f - 0.5f * cosf(frame * 6.2831853f / 72);
        int gx, gy, gw, gh;
        bool glow_dirty = glow_step(k, &gx, &gy, &gw, &gh);
        if (capture >= 0) {
            uint8_t m = pressed_input();
            int32_t left = (int32_t)(capture_until - ui_hal_ms());
            if (m != MAP_NONE) {
                assign(capture, m);
                capture = -1;
                ui_input_flush();   /* the press that chose it does nothing more */
                redraw = true;
            } else if (left <= 0) {
                capture = -1;
                ui_input_flush();
                redraw = true;
            } else if ((uint32_t)left / 1000 != shown_secs) {
                shown_secs = (uint32_t)left / 1000;
                redraw = true;
            }
        } else {
            uint32_t in = ui_input(NULL);
            if (in & UI_BTN_B) break;
            if (in & UI_BTN_UP) row = (row + N_ROWS - 1) % N_ROWS, redraw = true;
            if (in & UI_BTN_DOWN) row = (row + 1) % N_ROWS, redraw = true;
            if (in & (UI_BTN_LEFT | UI_BTN_L)) dev = (dev + DEV_COUNT - 1) % DEV_COUNT, redraw = true;
            if (in & (UI_BTN_RIGHT | UI_BTN_R)) dev = (dev + 1) % DEV_COUNT, redraw = true;
            if (in & UI_BTN_A) {
                if (row == MAP_COUNT) {
                    settings_default_map(dev);
                } else {
                    dev = a_device();
                    capture = row;
                    capture_until = ui_hal_ms() + 6000;
                    capture_armed = false;
                    shown_secs = 6;
                    while (ui_hal_key_pressed()) {}
                }
                redraw = true;
            }
        }
        uint32_t l = capture >= 0 ? 0 : lit_now();
        if (l != lit) lit = l, redraw = true;
        if (ui_hints_stale()) redraw = true;
        if (redraw) {
            show();
        } else {
            ui_hal_wait_vblank();
            if (glow_dirty) ui_copy_rect(gx, gy, gw, gh);
        }
    }
    ui_fade_out(8);
}

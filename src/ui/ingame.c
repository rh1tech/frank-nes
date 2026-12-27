/*
 * frank-nes — the menu over a paused game (see ingame.h)
 *
 * The paused frame fills the screen at 2x, every other pixel black (an old
 * TV's dimmed picture), its 64 NES colours in the art entries; the slots'
 * pictures use the same 64, so the whole screen is one palette.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "ingame.h"

#include <stdio.h>
#include <string.h>

#include "browser_view.h"
#include "ui_core.h"

#define CARD_W 300
#define CARD_X ((640 - CARD_W) / 2)
#define CARD_Y 92
#define ITEM_Y (CARD_Y + 92)
#define ITEM_H 32

enum { M_RESUME, M_SAVE, M_LOAD, M_RESET, M_SETTINGS, M_QUIT, M_COUNT };
static const char *const labels[M_COUNT] = {"Resume", "Save state", "Load state", "Reset game", "Settings",
                                            "Quit to browser"};
#define CARD_H (92 + M_COUNT * ITEM_H + 48)

static const ingame_ctx_t *ctx;

void ingame_make_thumb(const uint8_t *shot, uint8_t *thumb) {
    for (int y = 0; y < THUMB_H; y++)
        for (int x = 0; x < THUMB_W; x++) thumb[y * THUMB_W + x] = shot[(2 * y) * 256 + 2 * x];
}

/* the paused game at 2x, dimmed, into the background */
static void draw_backdrop(void) {
    gfx_target(ui_bg);
    gfx_fill(0, 0, GFX_W, GFX_H, C_BLACK);
    for (int y = 0; y < 480; y++) {
        uint8_t *d = ui_bg + y * GFX_W;
        const int c = ctx->crop;   /* the picture as on the screen: cropped, as wide as it */
        if (y / 2 < c || y / 2 >= 240 - c) continue;
        const uint8_t *s = ctx->shot + (y / 2) * 256;
        for (int x = 0; x < 640; x++)
            d[x] = (x + y) & 1 ? C_BLACK : (uint8_t)(ART_BASE + (s[c + (x / 2) * (256 - 2 * c) / 320] & 63));
    }
    gfx_target(NULL);
}

static void palette(void) {
    theme_load_palette();
    for (int i = 0; i < 64; i++)
        pal_set(ART_BASE + i, (uint32_t)ctx->nes_rgb[i][0] << 16 | ctx->nes_rgb[i][1] << 8 | ctx->nes_rgb[i][2]);
}

static const uint8_t red_rows[PIX_H] = {RAMP_ACCENT + 15, RAMP_ACCENT + 15, RAMP_ACCENT + 15, RAMP_ACCENT + 14,
                                        RAMP_ACCENT + 13, RAMP_ACCENT + 12, RAMP_ACCENT + 11};

/* the card: PAUSED, the game's name, the items */
static void draw_card(int sel, const char *note) {
    memcpy(ui_back, ui_bg, GFX_W * GFX_H);
    gfx_target(ui_back);
    gfx_round_rect(CARD_X, CARD_Y, CARD_W, CARD_H, 14, RAMP_CARD);
    pix_draw_center(GFX_W / 2, CARD_Y + 22, "PAUSED", 3, 0, red_rows, C_BLACK);
    char title[128];
    bv_clean_name(ctx->title, title, sizeof title);
    int tw = text_width(&font_bold, title, -1);
    if (tw > CARD_W - 48) text_draw_fit(&font_bold, CARD_X + 24, CARD_Y + 66, CARD_W - 48, title, RAMP_ONCARD);
    else text_draw(&font_bold, GFX_W / 2 - tw / 2, CARD_Y + 66, title, RAMP_ONCARD);
    for (int i = 0; i < M_COUNT; i++) {
        int y = ITEM_Y + i * ITEM_H;
        if (i == sel) gfx_round_rect(CARD_X + 14, y, CARD_W - 28, ITEM_H - 4, 8, RAMP_ACCENT);
        text_draw(&font_body, CARD_X + 24, y + 19, labels[i], i == sel ? RAMP_ONSEL : RAMP_ONCARD);
    }
    char line[64];
    const char *hint = note ? note : ui_hint_line(line, sizeof line, "choose", "resume");
    text_level_max(note ? 15 : 9);
    text_draw_center(&font_small, GFX_W / 2, CARD_Y + CARD_H - 18, hint, RAMP_ONCARD);
    text_level_max(15);
    gfx_target(NULL);
}

/* ---- the slots ---- */

#define SLOT_X0 106
#define SLOT_Y0 120
#define SLOT_DX 236
#define SLOT_DY 158

static uint8_t *thumbs;          /* INGAME_SLOTS pictures, PSRAM */
static bool used[INGAME_SLOTS];

static void draw_slots(bool saving, int sel) {
    char line[64];
    memcpy(ui_back, ui_bg, GFX_W * GFX_H);
    gfx_target(ui_back);
    const int cx = 72, cy = 56, cw = 640 - 2 * cx, ch = 380;
    gfx_round_rect(cx, cy, cw, ch, 14, RAMP_CARD);
    pix_draw_center(GFX_W / 2, cy + 20, saving ? "SAVE STATE" : "LOAD STATE", 2, 0, red_rows, C_BLACK);
    for (int s = 0; s < INGAME_SLOTS; s++) {
        int x = SLOT_X0 + (s % 2) * SLOT_DX, y = SLOT_Y0 + (s / 2) * SLOT_DY;
        if (s == sel) gfx_round_rect(x - 6, y - 6, THUMB_W + 12, THUMB_H + 12, 6, RAMP_ACCENT);
        if (used[s]) {
            gfx_blit(x, y, thumbs + s * THUMB_W * THUMB_H, THUMB_W, THUMB_H, THUMB_W, ART_BASE, 1, 0, -1);
        } else {
            gfx_fill(x, y, THUMB_W, THUMB_H, C_BLACK);
            pix_draw_center(x + THUMB_W / 2, y + THUMB_H / 2 - 7, "EMPTY", 2, C_GREY_DARK, NULL, -1);
        }
        char label[16];
        snprintf(label, sizeof label, "Slot %d", s + 1);
        text_draw(&font_bold, x + THUMB_W + 12, y + 20, label, RAMP_ONCARD);
        text_level_max(9);
        text_draw(&font_small, x + THUMB_W + 12, y + 40, used[s] ? "Saved" : "Empty", RAMP_ONCARD);
        text_level_max(15);
    }
    text_level_max(9);
    text_draw_center(&font_small, GFX_W / 2, cy + ch - 16,
                     ui_hint_line(line, sizeof line, saving ? "save here" : "load", "back"), RAMP_ONCARD);
    text_level_max(15);
    gfx_target(NULL);
}

/* the slot chosen (-1: back) */
static int pick_slot(bool saving) {
    if (!thumbs) thumbs = ui_hal_alloc(INGAME_SLOTS * THUMB_W * THUMB_H);
    int sel = -1;
    for (int s = 0; s < INGAME_SLOTS; s++) {
        used[s] = thumbs && ctx->slot_thumb && ctx->slot_thumb(s, thumbs + s * THUMB_W * THUMB_H);
        if (sel < 0 && (saving || used[s])) sel = s;
    }
    if (sel < 0) sel = 0;
    draw_slots(saving, sel);
    ui_present();
    ui_input_flush();
    for (;;) {
        uint32_t in = ui_input(NULL);
        if (!in) {
            if (ui_hints_stale()) draw_slots(saving, sel), ui_present();
            ui_hal_wait_vblank();
            continue;
        }
        if (in & UI_BTN_B) return -1;
        if (in & UI_BTN_A && (saving || used[sel])) return sel;
        if (in & UI_BTN_LEFT) sel ^= 1;
        if (in & UI_BTN_RIGHT) sel ^= 1;
        if (in & (UI_BTN_UP | UI_BTN_DOWN)) sel ^= 2;
        draw_slots(saving, sel);
        ui_present();
    }
}

ig_result_t ingame_menu(const ingame_ctx_t *c) {
    ctx = c;
    palette();
    draw_backdrop();
    int sel = M_RESUME;
    draw_card(sel, NULL);
    ui_show(0);
    ui_present();
    ui_fade_in(10);
    ui_input_flush();
    for (;;) {
        uint32_t in = ui_input(NULL);
        if (!in) {
            if (ui_hints_stale()) draw_card(sel, NULL), ui_present();
            ui_hal_wait_vblank();
            continue;
        }
        if (in & (UI_BTN_B | UI_BTN_START | UI_BTN_MENU)) sel = M_RESUME, in = UI_BTN_A;
        if (in & UI_BTN_UP) sel = (sel + M_COUNT - 1) % M_COUNT;
        if (in & UI_BTN_DOWN) sel = (sel + 1) % M_COUNT;
        if (in & UI_BTN_A) {
            switch (sel) {
            case M_RESUME: ui_fade_out(8); return IG_RESUME;
            case M_RESET: ui_fade_out(8); return IG_RESET;
            case M_SETTINGS: ui_fade_out(8); return IG_SETTINGS;
            case M_QUIT: ui_fade_out(12); return IG_QUIT;
            case M_SAVE:
            case M_LOAD: {
                bool saving = sel == M_SAVE;
                int slot = pick_slot(saving);
                if (slot >= 0) {
                    bool ok = saving ? ctx->save(slot) : ctx->load(slot);
                    char note[40];
                    snprintf(note, sizeof note, ok ? "%s slot %d" : "Could not %s slot %d",
                             ok ? (saving ? "Saved to" : "Loaded") : (saving ? "save to" : "load"), slot + 1);
                    draw_card(sel, note);
                    ui_present();
                    for (int f = 0; f < 40; f++) ui_hal_wait_vblank();
                    if (ok) {
                        ui_fade_out(8);
                        return IG_RESUME;
                    }
                }
                ui_input_flush();
                break;
            }
            }
        }
        draw_card(sel, NULL);
        ui_present();
    }
}

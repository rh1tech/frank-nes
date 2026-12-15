/*
 * frank-nes — the ROM browser's picture (see browser_view.h)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "browser_view.h"

#include <stdio.h>
#include <string.h>

#include "ui_core.h"

/* ---- pixel icons: one character a pixel, '.' clear ---- */

typedef struct {
    int w, h;
    const char *const *rows;
} icon_t;

static const char *const folder_rows[] = {
    "DDDDD.........",
    "DGGGGD........",
    "DDDDDDDDDDDDDD",
    "DGGGGGGGGGGGGD",
    "DGGGGGGGGGGGGD",
    "DGGGGGGGGGGGGD",
    "DGGGGGGGGGGGGD",
    "DGGGGGGGGGGGGD",
    "DDDDDDDDDDDDDD",
};
static const char *const cart_rows[] = {
    ".WWWWWWWWWW.",
    "WMMMMMMMMMMW",
    "WWWWWWWWWWWW",
    "WKKKKKKKKKKW",
    "WKRRRRRRRRKW",
    "WKKKKKKKKKKW",
    "WKKKKKKKKKKW",
    "WWWWWWWWWWWW",
    "WMWMWMWMWMWW",
    "WWWWWWWWWWWW",
};
static const char *const up_rows[] = {
    "...##...",
    "..####..",
    ".######.",
    "##.##.##",
    "...##...",
    "...##...",
    "...#####",
    "...#####",
};
static const char *const file_rows[] = {
    "MMMMMM..",
    "M....MM.",
    "M....MMM",
    "M......M",
    "M......M",
    "M......M",
    "M......M",
    "MMMMMMMM",
};
static const icon_t icon_folder = {14, 9, folder_rows};
static const icon_t icon_cart = {12, 10, cart_rows};
static const icon_t icon_up = {8, 8, up_rows};
static const icon_t icon_file = {8, 8, file_rows};

/* the cartridge drawn for a game without box art takes its colours from the
 * art entries (bv_placeholder_palette), so they fade with the detail */
enum { PH_GREY, PH_GREY_MID, PH_GREY_DARK, PH_RED, PH_GOLD, PH_GOLD_DARK, PH_COUNT };

void bv_placeholder_palette(void) {
    static const uint32_t rgb[PH_COUNT] = {RGB_GREY, RGB_GREY_MID, RGB_GREY_DARK, RGB_RED, RGB_GOLD, RGB_GOLD_DARK};
    for (int i = 0; i < PH_COUNT; i++) pal_set(ART_BASE + i, rgb[i]);
}

static uint8_t icon_colour(char c) {
    static const char keys[] = "WMKRGD";   /* in PH_* order */
    if (c == '#') c = 'M';
    const char *k = strchr(keys, c);
    if (!k) return 0;
    static const uint8_t flat[PH_COUNT] = {C_GREY, C_GREY_MID, C_GREY_DARK, C_RED, C_GOLD, C_GOLD_DARK};
    return flat[k - keys];
}

static void draw_icon(const icon_t *ic, int x, int y) {
    for (int j = 0; j < ic->h; j++)
        for (int i = 0; i < ic->w; i++) {
            char c = ic->rows[j][i];
            if (c != '.') gfx_fill(x + i, y + j, 1, 1, icon_colour(c));
        }
}

void bv_clean_name(const char *file, char *out, int n) {
    snprintf(out, (size_t)n, "%s", file);
    char *dot = strrchr(out, '.');
    if (dot && dot != out) *dot = 0;
    for (;;) {
        int l = (int)strlen(out);
        while (l > 0 && out[l - 1] == ' ') out[--l] = 0;
        if (l < 3 || (out[l - 1] != ')' && out[l - 1] != ']')) break;
        char open = out[l - 1] == ')' ? '(' : '[';
        char *o = strrchr(out, open);
        if (!o || o == out) break;
        *o = 0;
    }
    if (!out[0]) snprintf(out, (size_t)n, "%s", file);
}

void bv_collapse_space(char *s) {
    char *const start = s;
    char *d = s;
    bool gap = false;
    for (; *s; s++) {
        if (*s == ' ' || *s == '\n' || *s == '\r' || *s == '\t') {
            gap = true;
            continue;
        }
        if (gap && d != start) *d++ = ' ';   /* one space for the run; none at the start */
        *d++ = *s;
        gap = false;
    }
    *d = 0;
}

/* ---- the page ---- */

void bv_draw_page(const char *board, const char *version) {
    gfx_fill(0, 0, GFX_W, BV_HEADER_H, C_BAR);
    gfx_fill(0, BV_HEADER_H - 2, GFX_W, 2, C_RED);
    gfx_fill(0, BV_HEADER_H, GFX_W, BV_FOOTER_Y - BV_HEADER_H, C_BG);
    gfx_fill(0, BV_FOOTER_Y, GFX_W, GFX_H - BV_FOOTER_Y, C_BAR);
    gfx_hline(0, BV_FOOTER_Y, GFX_W, C_DIVIDER);

    /* the logo: FRANK in the console's greys, NES in its red */
    static const uint8_t grey_rows[PIX_H] = {RAMP_CHROME + 15, RAMP_CHROME + 15, RAMP_CHROME + 14,
                                             RAMP_CHROME + 13, RAMP_CHROME + 12, RAMP_CHROME + 11,
                                             RAMP_CHROME + 10};
    static const uint8_t red_rows[PIX_H] = {RAMP_ACCENT + 15, RAMP_ACCENT + 15, RAMP_ACCENT + 15,
                                            RAMP_ACCENT + 14, RAMP_ACCENT + 13, RAMP_ACCENT + 12,
                                            RAMP_ACCENT + 11};
    int x = pix_draw(BV_LOGO_X, 15, "FRANK", 3, 0, grey_rows, C_BLACK);
    pix_draw(x + 12, 15, "NES", 3, 0, red_rows, C_BLACK);

    char right[48];
    snprintf(right, sizeof right, "%s  \xC2\xB7  v%s", board, version);
    text_level_max(9);
    text_draw(&font_small, GFX_W - 24 - text_width(&font_small, right, -1), 31, right, RAMP_CHROME);
    text_level_max(15);
}

/* ---- the list ---- */

static void size_text(char *buf, size_t n, uint32_t size) {
    if (size >= 1024 * 1024) snprintf(buf, n, "%lu.%lu MB", (unsigned long)(size >> 20), (unsigned long)((size >> 10) % 1024 * 10 / 1024));
    else snprintf(buf, n, "%lu KB", (unsigned long)((size + 1023) >> 10));
}

void bv_draw_row(const bv_t *v, int i, int y, bool chosen) {
    const bv_entry_t *e = v->entry(i, v->ctx);
    const int x = BV_LIST_X;
    uint8_t text_ramp = RAMP_TEXT, dim_ramp = RAMP_MUTED;
    if (chosen) {
        gfx_round_rect(x - 8, y, BV_LIST_W + 16, BV_ROW_H - 2, 7, RAMP_ACCENT);
        text_ramp = dim_ramp = RAMP_ONSEL;
    }
    const icon_t *ic = e->kind == BV_DIR ? &icon_folder : e->kind == BV_ROM ? &icon_cart
                     : e->kind == BV_UP ? &icon_up : &icon_file;
    draw_icon(ic, x + (14 - ic->w) / 2, y + (BV_ROW_H - 2 - ic->h) / 2);
    int name_x = x + 22, name_w = BV_LIST_W - 22;
    if ((e->kind == BV_ROM || e->kind == BV_FILE) && !text_is_crisp()) {   /* composite: the name, all the width */
        char s[16];
        size_text(s, sizeof s, e->size);
        int sw = text_width(&font_small, s, -1);
        text_level_max(chosen ? 12 : 15);
        text_draw(&font_small, x + BV_LIST_W - sw, y + 16, s, dim_ramp);
        text_level_max(15);
        name_w -= sw + 10;
    }
    const char *name = e->kind == BV_UP ? ".." : e->name;
    if (e->kind == BV_DIR) {
        text_draw_fit(&font_bold, name_x, y + 17, name_w, name, text_ramp);
    } else {
        /* the ROM's name without its extension */
        char n[256];
        snprintf(n, sizeof n, "%s", name);
        char *dot = strrchr(n, '.');
        if (dot && e->kind == BV_ROM) *dot = 0;
        text_draw_fit(&font_body, name_x, y + 17, name_w, n, text_ramp);
    }
}

void bv_draw_list(const bv_t *v) {
    /* the path, as a breadcrumb, and how many entries */
    char count[24];
    snprintf(count, sizeof count, "%d", v->count);
    int cw = text_width(&font_small, count, -1);
    text_draw(&font_small, BV_LIST_X + BV_LIST_W - cw, 80, count, RAMP_MUTED);
    text_draw_fit(&font_small, BV_LIST_X, 80, BV_LIST_W - cw - 20, v->path, RAMP_ACCENT);

    for (int r = 0; r < BV_ROWS && v->top + r < v->count; r++) {
        int i = v->top + r;
        bv_draw_row(v, i, BV_LIST_Y + r * BV_ROW_H, i == v->sel);
    }
    const int tx = BV_LIST_X + BV_LIST_W + 12;
    if (v->count <= BV_ROWS) {
        /* the panels' divider, where the scroll bar would be: with a scroll
         * bar a line beside it would only double it */
        gfx_fill(tx, BV_HEADER_H + 16, 1, BV_FOOTER_Y - BV_HEADER_H - 32, C_DIVIDER);
    } else {
        const int ty = BV_LIST_Y, th = BV_ROWS * BV_ROW_H - 2;
        gfx_fill(tx, ty, 2, th, C_DIVIDER);
        int h = th * BV_ROWS / v->count;
        if (h < 16) h = 16;
        int y = ty + (th - h) * v->top / (v->count - BV_ROWS);
        gfx_fill(tx, y, 2, h, C_GREY_MID);
    }
    if (v->count == 0) text_draw(&font_body, BV_LIST_X, BV_LIST_Y + 17, "This folder is empty", RAMP_MUTED);
}

/* ---- the detail ---- */

/* An NES cartridge in pixel steps, for a game without box art: the grey
 * shell, its top ridge, the label (the title in the pixel font), the grip */
static void draw_cartridge(int x, int y, int w, int h, const char *title) {
    const int s = 3;   /* the shell's pixel */
    const uint8_t grey = ART_BASE + PH_GREY, mid = ART_BASE + PH_GREY_MID;
    gfx_fill(x + s, y, w - 2 * s, h, grey);
    gfx_fill(x, y + s, w, h - 2 * s, grey);
    gfx_fill(x + s, y + s * 2, w - 2 * s, s, mid);                   /* the top ridge */
    const int lx = x + 4 * s, ly = y + 6 * s, lw = w - 8 * s, lh = h * 11 / 20;
    gfx_fill(lx, ly, lw, lh, ART_BASE + PH_GREY_DARK);               /* the label */
    gfx_fill(lx + s, ly + s, lw - 2 * s, s * 2, ART_BASE + PH_RED);
    for (int k = 0; k < 6; k++) gfx_fill(x + 4 * s, ly + lh + 6 * s + k * 3 * s, w - 8 * s, s, mid);   /* the grip */
    /* the title on the label: as many words a line as fit, a word too long
     * for a line cut where the line ends */
    char t[64];
    snprintf(t, sizeof t, "%s", title ? title : "");
    for (char *p = t; *p; p++) if (*p >= 'a' && *p <= 'z') *p = (char)(*p - 32);
    const char *p = t;
    for (int line = 0; *p && line < 5; line++) {
        while (*p == ' ') p++;
        int n = 0, brk = 0;
        char buf[64];
        while (p[n]) {
            snprintf(buf, sizeof buf, "%.*s", n + 1, p);
            if (pix_width(buf, 1) > lw - 12) break;
            n++;
            if (!p[n] || p[n] == ' ') brk = n;
        }
        if (!p[n]) brk = n;
        if (!brk) brk = n;   /* one word wider than the label */
        if (!brk) break;
        snprintf(buf, sizeof buf, "%.*s", brk, p);
        pix_draw(lx + 6, ly + 6 * s + line * 11, buf, 1, grey, NULL, -1);
        p += brk;
    }
}

static void pill(int *x, int y, const char *label, uint8_t ramp) {
    int w = text_width(&font_small, label, -1) + 16;
    gfx_round_frame(*x, y, w, 20, 10, ramp);
    text_draw(&font_small, *x + 8, y + 14, label, ramp);
    *x += w + 6;
}

void bv_draw_detail(const bv_t *v, int dx) {
    const int ax = BV_DETAIL_X + dx, ay = BV_ART_Y;
    const bv_entry_t *e = v->count ? v->entry(v->sel, v->ctx) : NULL;
    if (!e || e->kind != BV_ROM) return;   /* a folder says all it has in the list */
    char clean[128];
    bv_clean_name(e->name, clean, sizeof clean);
    /* ScreenScraper names what is no game "ZZZ(notgame):..." */
    const bool real = v->title && v->title[0] && strncmp(v->title, "ZZZ(notgame)", 12) != 0;
    const char *title = real ? v->title : clean;
    if (v->art) {
        int ox = ax + (BV_ART_W - v->art->w) / 2, oy = ay + (BV_ART_H - v->art->h) / 2;
        gfx_shadow(ox, oy + 6, v->art->w, v->art->h, 6, 14, 11, RAMP_SHADOW);
        gfx_blit(ox, oy, v->art->px, v->art->w, v->art->h, v->art->w, ART_BASE, 1, 6, -1);
    } else {
        gfx_shadow(ax + 10, ay + 20, BV_ART_W - 20, BV_ART_H - 24, 4, 14, 9, RAMP_SHADOW);
        draw_cartridge(ax + 10, ay + 14, BV_ART_W - 20, BV_ART_H - 24, title);
    }

    /* beside the art: what it is, the title, the facts */
    const int tx = BV_DETAIL_X + BV_ART_W + 16, tw = 640 - 24 - tx;
    text_draw(&font_small, tx, ay + 12, "NES GAME", RAMP_ACCENT);
    int y = ay + 44;
    y -= 4;
    int lines = text_draw_wrap(&font_head, tx, y, tw, 28, 4, title, RAMP_TEXT, true);
    y += (lines - 1) * 28 + 26;

    char buf[96] = "";
    if (v->year && v->year[0]) snprintf(buf, sizeof buf, "%s", v->year);
    if (v->publisher && v->publisher[0]) {
        size_t l = strlen(buf);
        snprintf(buf + l, sizeof buf - l, "%s%s", l ? "  \xC2\xB7  " : "", v->publisher);
    }
    if (buf[0]) {
        y = y + 20 * text_draw_wrap(&font_bold, tx, y, tw, 20, 2, buf, RAMP_MUTED, true);
    }
    if (v->genre && v->genre[0]) {
        y += 2;
        y = y + 17 * text_draw_wrap(&font_small, tx, y, tw, 17, 2, v->genre, RAMP_MUTED, true);
    }
    if (v->players && v->players[0]) {
        int px = tx;
        snprintf(buf, sizeof buf, "%s PLAYER%s", v->players, strcmp(v->players, "1") ? "S" : "");
        pill(&px, y, buf, RAMP_ACCENT);
    }

    /* under the art: the description */
    if (v->desc && v->desc[0]) {
        const int dy = BV_ART_Y + BV_ART_H + 30;
        int max_lines = (BV_FOOTER_Y - 12 - dy) / 20 + 1;
        text_level_max(12);
        text_draw_wrap(&font_body, BV_DETAIL_X, dy, BV_DETAIL_W, 20, max_lines, v->desc, RAMP_TEXT, true);
        text_level_max(15);
    }
}

/* ---- the footer: the pad's buttons as on the pad ---- */

void bv_draw_footer(const bv_t *v) {
    const int y = BV_FOOTER_Y + 13;
    const bv_entry_t *e = v->count ? v->entry(v->sel, v->ctx) : NULL;
    int x = 24;
    if (e) x = ui_hint(x, y, UI_BTN_A, e->kind == BV_ROM ? "Play" : "Open");
    x = ui_hint(x, y, UI_BTN_B, "Back");
    x = ui_hint(x, y, UI_BTN_MENU, "Settings");
    if (v->count) {
        char pos[24];
        snprintf(pos, sizeof pos, "%d / %d", v->sel + 1, v->count);
        text_level_max(9);
        text_draw(&font_small, GFX_W - 24 - text_width(&font_small, pos, -1), y + 18, pos, RAMP_CHROME);
        text_level_max(15);
    }
}

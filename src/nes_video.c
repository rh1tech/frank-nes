/*
 * frank-nes — the game picture on frank-sdk's video.
 *
 * QuickNES renders into its own double buffer (272 bytes a row); the row
 * callback copies the visible 256 pixels of a row into a 320-byte line with
 * black bars on both sides, in the line interrupt. A small ring of lines,
 * as a back-end may ask for the next row before it is done with this one.
 *
 * The CRT look (nes_video_set_crt) shows the game in 640x480 instead: each
 * NES pixel 2x2, the second of each pair of lines a darker copy of the
 * first (the scanline), and with the grille the columns tinted red, green,
 * blue in turn. The palette holds the frame's colours four times (three
 * tints and the dark copy, 64 entries each; entry 63 of each black), and
 * a table from QuickNES's pixel to two output pixels makes a line.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "nes_video.h"

#include <string.h>

#include "frank/platform.h"
#include "frank/video.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"

#define ROW_RING 4

static uint8_t arena[UI_W * UI_H] __attribute__((aligned(8)));
static uint8_t rows[ROW_RING][FRANK_VIDEO_W] __attribute__((aligned(4)));
static uint8_t black_row[UI_W] __attribute__((aligned(4)));   /* the wider mode's */

static const uint8_t *volatile shown;   /* the frame on screen */
static volatile long shown_pitch;
static const uint8_t *volatile pending; /* posted, taken at the next vblank */
static volatile long pending_pitch;
static volatile int crop;
static volatile bool ui_want, ui_on;   /* the menus' 640x480: asked for, shown */

/* The NES's 256 pixels (less the cropped columns) over the line's 320, as a
 * television shows them (4:3): each of the 320 columns' pixel */
static uint8_t column[FRANK_VIDEO_W];
static void columns_build(int c) {
    for (int x = 0; x < FRANK_VIDEO_W; x++)
        column[x] = (uint8_t)(c + (2 * x + 1) * (NES_W - 2 * c) / (2 * FRANK_VIDEO_W));
}

/* ---- the CRT look ---- */

#define CRT_SET 64                      /* palette entries a set; the last one black */
typedef struct {
    uint16_t even[3][256];   /* QuickNES's pixel -> two output pixels, by column % 3 */
    uint16_t odd[256];       /* the scanline */
} crt_lut_t;
static crt_lut_t crt_luts[2];
static const crt_lut_t *volatile crt_shown, *volatile crt_pending;
static uint8_t crt_lines[ROW_RING][UI_W] __attribute__((aligned(4)));
static int crt_mode, crt_strength;     /* asked for (CRT_*, 0..10) */
static volatile bool game_hi, game_hi_on;   /* the game in 640x480: asked for, shown */

static const uint8_t *__not_in_flash_func(crt_row)(uint32_t y) {
    const uint8_t *f = shown;
    const crt_lut_t *L = crt_shown;
    const int c = crop, ny = (int)(y >> 1);
    if (!f || !L || y >= UI_H || ny < c || ny >= NES_H - c) return black_row;
    uint8_t *line = crt_lines[y & (ROW_RING - 1)];
    const uint8_t *s = f + ny * shown_pitch;
    const uint8_t *m = column;
    uint16_t *d = (uint16_t *)line;
    if (y & 1) {
        const uint16_t *t = L->odd;
        for (int x = 0; x < FRANK_VIDEO_W; x++) d[x] = t[s[m[x]]];
    } else {
        const uint16_t *t0 = L->even[0], *t1 = L->even[1], *t2 = L->even[2];
        int x = 0;
        for (; x + 3 <= FRANK_VIDEO_W; x += 3) {
            d[x] = t0[s[m[x]]];
            d[x + 1] = t1[s[m[x + 1]]];
            d[x + 2] = t2[s[m[x + 2]]];
        }
        for (int p = 0; x < FRANK_VIDEO_W; p++, x++) d[x] = (p ? t1 : t0)[s[m[x]]];
    }
    return line;
}

/* The frame's colours to slots (the same colour twice, one slot), the four
 * sets of them into pal, the tables into L */
static void crt_build(crt_lut_t *L, uint8_t (*pal)[3], const uint8_t (*rgb)[3], int count) {
    uint32_t col[CRT_SET - 1];
    int used = 0;
    uint8_t slot[256];
    for (int i = 0; i < count; i++) {
        const uint32_t c = (uint32_t)rgb[i][0] << 16 | (uint32_t)rgb[i][1] << 8 | rgb[i][2];
        int j = 0;
        while (j < used && col[j] != c) j++;
        if (j == used) {
            if (used < CRT_SET - 1) {
                col[used++] = c;
            } else {   /* more colours than a set holds (rare): the nearest */
                int best = 0x7FFFFFFF;
                for (int k = 0; k < used; k++) {
                    int dr = (int)(col[k] >> 16) - rgb[i][0], dg = (int)(col[k] >> 8 & 255) - rgb[i][1],
                        db = (int)(col[k] & 255) - rgb[i][2];
                    int e = dr * dr + dg * dg + db * db;
                    if (e < best) best = e, j = k;
                }
            }
        }
        slot[i] = (uint8_t)j;
    }
    /* the sets: the line's colours brightened a little for the dark line
     * beside it; with the grille, each tint keeps its primary and dims the
     * other two */
    const int st = crt_strength;
    const int lift = 256 + st * 5, dark = 256 - st * 18;   /* /256 */
    const bool grille = crt_mode == CRT_GRILLE;
    memset(pal, 0, 256 * 3);
    for (int j = 0; j < used; j++) {
        const int c3[3] = {(int)(col[j] >> 16), (int)(col[j] >> 8 & 255), (int)(col[j] & 255)};
        for (int t = 0; t < 3; t++)
            for (int ch = 0; ch < 3; ch++) {
                int v = c3[ch] * lift >> 8;
                if (grille && ch != t) v = v * 180 >> 8;
                pal[t * CRT_SET + j][ch] = (uint8_t)(v > 255 ? 255 : v);
            }
        for (int ch = 0; ch < 3; ch++) pal[3 * CRT_SET + j][ch] = (uint8_t)(c3[ch] * dark >> 8);
    }
    /* output columns 64 + 2x and 65 + 2x: tints (1 + 2p) % 3 and (2 + 2p) % 3, p = x % 3 */
    for (int p = 0; p < 3; p++) {
        const int a = (1 + 2 * p) % 3 * CRT_SET, b = (2 + 2 * p) % 3 * CRT_SET;
        for (int i = 0; i < 256; i++) {
            const int sl = i < count ? slot[i] : CRT_SET - 1;
            L->even[p][i] = (uint16_t)((a + sl) | (b + sl) << 8);
        }
    }
    for (int i = 0; i < 256; i++) L->odd[i] = (uint16_t)((3 * CRT_SET + (i < count ? slot[i] : CRT_SET - 1)) * 0x0101u);
}

/* The one-pin composite has no 640x480: the menus are halved onto its
 * 320x240, each pixel the brightest of its 2x2 by the menus' palette, so
 * thin light text stays (frank-build's) */
#if FRANK_VIDEO_OUT_CVBS
#define UI_HALF 1
static uint8_t ui_lum[256];
static const uint8_t *__not_in_flash_func(half_row)(uint32_t y) {
    if (y >= UI_H / 2) return NULL;
    uint8_t *line = rows[y & (ROW_RING - 1)];
    const uint8_t *a = arena + 2 * y * UI_W, *b = a + UI_W;
    for (int x = 0; x < UI_W / 2; x++, a += 2, b += 2) {
        uint8_t p = a[0];
        if (ui_lum[a[1]] > ui_lum[p]) p = a[1];
        if (ui_lum[b[0]] > ui_lum[p]) p = b[0];
        if (ui_lum[b[1]] > ui_lum[p]) p = b[1];
        line[x] = p;
    }
    return line;
}
#else
#define UI_HALF 0
#endif

static const uint8_t *__not_in_flash_func(row_cb)(uint32_t y) {
#if UI_HALF
    if (ui_on) return half_row(y);
#else
    if (ui_on) return y < UI_H ? arena + y * UI_W : NULL;
#endif
    if (game_hi_on) return crt_row(y);
    const uint8_t *f = shown;
    int c = crop;
    if (!f || (int)y < c || (int)y >= NES_H - c) return black_row;
    uint8_t *line = rows[y & (ROW_RING - 1)];
    const uint8_t *s = f + y * shown_pitch, *m = column;
    for (int x = 0; x < FRANK_VIDEO_W; x += 4) {
        line[x] = s[m[x]];
        line[x + 1] = s[m[x + 1]];
        line[x + 2] = s[m[x + 2]];
        line[x + 3] = s[m[x + 3]];
    }
    return line;
}

static void __not_in_flash_func(vsync_cb)(void) {
    ui_on = ui_want;   /* the same vblank as frank-sdk's mode change */
    game_hi_on = game_hi;
    const uint8_t *p = pending;
    if (p) {
        shown_pitch = pending_pitch;
        shown = p;
        if (crt_pending) crt_shown = crt_pending;
        pending = NULL;
        crt_pending = NULL;
    }
}

static void core1_main(void) {
    frank_video_start();   /* the line IRQ on this core */
    for (;;) __wfi();
}

void nes_video_init(void) {
    columns_build(crop);
    memset(black_row, NES_VIDEO_BLACK, sizeof black_row);
    for (int i = 0; i < ROW_RING; i++) memset(rows[i], NES_VIDEO_BLACK, sizeof rows[i]);
    static uint8_t rgb[256][3];   /* all black to start */
    frank_video_init();
    frank_video_set_palette(&rgb[0][0], 3);
    frank_video_set_row_callback(row_cb);
    frank_video_set_vsync_callback(vsync_cb);
}

void nes_video_start(void) { frank_launch_core1(core1_main); }

int nes_video_palette_end(void) { return NES_VIDEO_BLACK; }

void nes_video_post(const uint8_t *pixels, long pitch, const uint8_t (*rgb)[3], int count) {
    static uint8_t pal[256][3];
    if (count > NES_VIDEO_BLACK) count = NES_VIDEO_BLACK;
    if (game_hi) {
        /* the table the screen is not reading: the other one */
        crt_lut_t *L = &crt_luts[crt_shown == &crt_luts[0]];
        crt_build(L, pal, rgb, count);
        frank_video_set_palette(&pal[0][0], 3);
        pending_pitch = pitch;
        crt_pending = L;
        pending = pixels;
        return;
    }
    memcpy(pal, rgb, (size_t)count * 3);
    pal[NES_VIDEO_BLACK][0] = pal[NES_VIDEO_BLACK][1] = pal[NES_VIDEO_BLACK][2] = 0;
    frank_video_set_palette(&pal[0][0], 3);
    pending_pitch = pitch;
    pending = pixels;
}

void nes_video_set_crop(int px) {
    crop = px == 8 || px == 16 ? px : 0;
    columns_build(crop);
}

void nes_video_blank(void) {
    pending = NULL;
    shown = NULL;
}

void nes_video_wait_vblank(void) {
    uint32_t f = frank_video_frame_count();
    while (frank_video_frame_count() == f) tight_loop_contents();
}

uint32_t nes_video_frames(void) { return frank_video_frame_count(); }

uint8_t *nes_video_arena(void) { return arena; }

bool nes_video_set_ui(bool on) {
    if (on == ui_want) return true;
    /* black first: the frame of the change shows the other mode's rows */
    static const uint8_t black[256][3];
    frank_video_set_palette(&black[0][0], 3);
    nes_video_wait_vblank();
    shown = pending = NULL;   /* the game's frame is in the arena: gone either way */
    crt_shown = crt_pending = NULL;
    const bool hi = on || crt_mode != CRT_OFF;
    ui_want = on;
    game_hi = !on && hi;
    if (!frank_video_set_mode(hi ? UI_W : FRANK_VIDEO_W, hi ? UI_H : FRANK_VIDEO_H)) {
        game_hi = false;
        /* no 640x480: no CRT look, and the menus halved where the output has no other way (cvbs) */
        if ((on && !UI_HALF) || !frank_video_set_mode(FRANK_VIDEO_W, FRANK_VIDEO_H)) {
            ui_want = !on;
            return false;
        }
    }
    nes_video_wait_vblank();   /* (the row callback follows at that vblank at the latest) */
#if UI_HALF
    /* the halved menus used the game's lines, the bars beside its picture too */
    if (!on) for (int i = 0; i < ROW_RING; i++) memset(rows[i], NES_VIDEO_BLACK, sizeof rows[i]);
#endif
    return true;
}

bool nes_video_ui(void) { return ui_on; }

void nes_video_set_crt(int mode, int strength) {
    crt_mode = mode;
    crt_strength = strength < 0 ? 0 : strength > 10 ? 10 : strength;
}

void nes_video_set_ui_palette(const uint8_t (*rgb)[3]) {
#if UI_HALF
    for (int i = 0; i < 256; i++) ui_lum[i] = (uint8_t)((rgb[i][0] * 77 + rgb[i][1] * 150 + rgb[i][2] * 29) >> 8);
#endif
    frank_video_set_palette(&rgb[0][0], 3);
}

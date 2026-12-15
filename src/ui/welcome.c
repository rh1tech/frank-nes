/*
 * frank-nes — the welcome screen (see welcome.h)
 *
 * Each frame the logo's rectangle is composed off-screen (the letters at
 * their place in the drop) and copied in after the vertical blank; the
 * stars are single pixels moved on the screen itself, where the page is
 * bare. The tune is two square-wave voices, a frame of samples at a time.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "welcome.h"

#include <stdio.h>
#include <string.h>

#include "ui_core.h"

#define SCALE 8
#define LOGO_Y 150                     /* the letters' top, landed */
#define LOGO_RECT 0, 0, 640, LOGO_Y + PIX_H * SCALE + 20
#define BAR_Y (LOGO_Y + PIX_H * SCALE + 26)
#define TAG_Y (BAR_Y + 34)
#define PRESS_Y 352
#define DROP 26                        /* frames a letter takes to land */
#define STAGGER 5                      /* frames between letters */
#define N_STARS 90
#define STAR_TOP 40
#define STAR_BOTTOM 440

static const char logo[] = "FRANK NES";

/* ---- the tune: a rising arpeggio for the letters, a chord when they land ---- */

typedef struct {
    int frame;      /* starts at this frame */
    int len;        /* frames */
    float hz;       /* voice 0 */
    float hz2;      /* voice 1, 0: none */
} note_t;

static const note_t tune[] = {
    {4, 5, 523.25f, 0},      /* C5 */
    {9, 5, 659.25f, 0},      /* E5 */
    {14, 5, 783.99f, 0},     /* G5 */
    {19, 5, 1046.5f, 0},     /* C6 */
    {29, 5, 783.99f, 0},
    {34, 5, 880.0f, 0},      /* A5 */
    {39, 5, 1046.5f, 0},
    {48, 30, 1318.5f, 659.25f},   /* E6 over E5 */
    {-1, 0, 0, 0},
};

static uint32_t ph[2];

static void tune_frame(int f) {
    int16_t buf[735];
    float hz[2] = {0, 0};
    int age = 0, len = 1;
    for (const note_t *n = tune; n->frame >= 0; n++)
        if (f >= n->frame && f < n->frame + n->len) {
            hz[0] = n->hz, hz[1] = n->hz2;
            age = f - n->frame, len = n->len;
        }
    /* a plucked envelope: loud, then down to nothing over the note */
    int vol = hz[0] > 0 ? 2600 * (len - age) / len : 0;
    for (int i = 0; i < 735; i++) {
        int v = 0;
        for (int k = 0; k < 2; k++) {
            if (hz[k] <= 0) continue;
            ph[k] += (uint32_t)(hz[k] * 97391.5f);   /* 2^32 / 44100 */
            v += ph[k] < 0x40000000u ? vol : -vol / 3;   /* 25 % duty: the NES pulse */
        }
        buf[i] = (int16_t)v;
    }
    ui_hal_audio(buf, 735);
}

/* ---- the stars ---- */

typedef struct {
    int16_t x, y;
    uint8_t speed, c;
} star_t;

static star_t stars[N_STARS];
static uint32_t rng = 0x2545F491u;

static uint32_t rnd(void) {
    rng ^= rng << 13, rng ^= rng >> 17, rng ^= rng << 5;
    return rng;
}

static void stars_init(void) {
    for (int i = 0; i < N_STARS; i++) {
        stars[i].x = (int16_t)(rnd() % 640);
        stars[i].y = (int16_t)(STAR_TOP + rnd() % (STAR_BOTTOM - STAR_TOP));
        stars[i].speed = (uint8_t)(1 + rnd() % 3);
        static const uint8_t cols[3] = {C_GREY_DARK, C_GREY_MID, C_GREY};
        stars[i].c = cols[stars[i].speed - 1];
    }
}

/* moved on the screen itself, only over bare page */
static void stars_step(uint8_t *fb) {
    for (int i = 0; i < N_STARS; i++) {
        star_t *s = &stars[i];
        int o = s->y * GFX_W + s->x;
        if (fb[o] == s->c) fb[o] = C_BG;
        s->x -= s->speed;
        if (s->x < 0) s->x = (int16_t)(639 - rnd() % 8), s->y = (int16_t)(STAR_TOP + rnd() % (STAR_BOTTOM - STAR_TOP));
        o = s->y * GFX_W + s->x;
        if (fb[o] == C_BG) fb[o] = s->c;
    }
}

/* ---- the letters ---- */

/* a ball's bounce: 0 at the start (high above), 256 landed, with one small hop */
static int bounce(int t) {
    if (t <= 0) return 0;
    if (t >= DROP) return 256;
    int fall = DROP * 2 / 3;
    if (t < fall) return t * t * 256 / (fall * fall);   /* falling, faster and faster */
    int u = t - fall, n = DROP - fall;                   /* the hop: up a little, down again */
    return 256 - (u * (n - u) * 4 * 18) / (n * n);
}

static const uint8_t grey_rows[PIX_H] = {RAMP_CHROME + 15, RAMP_CHROME + 15, RAMP_CHROME + 14, RAMP_CHROME + 13,
                                         RAMP_CHROME + 12, RAMP_CHROME + 11, RAMP_CHROME + 10};
static const uint8_t red_rows[PIX_H] = {RAMP_ACCENT + 15, RAMP_ACCENT + 15, RAMP_ACCENT + 15, RAMP_ACCENT + 14,
                                        RAMP_ACCENT + 13, RAMP_ACCENT + 12, RAMP_ACCENT + 11};

static void draw_logo(int f) {
    ui_back_restore(LOGO_RECT);
    gfx_target(ui_back);
    gfx_clip(0, 0, 640, LOGO_Y + PIX_H * SCALE + 20);
    int x = GFX_W / 2 - pix_width(logo, SCALE) / 2, k = 0;
    for (const char *p = logo; *p; p++) {
        char one[2] = {*p, 0};
        int w = pix_width(one, SCALE);
        if (*p != ' ') {
            int b = bounce(f - k * STAGGER);
            int y = LOGO_Y - (256 - b) * 200 / 256;
            bool red = p >= logo + 6;   /* NES */
            if (b > 0) pix_draw(x, y, one, SCALE, 0, red ? red_rows : grey_rows, C_BLACK);
            k++;
        }
        x += w + SCALE;
    }
    gfx_noclip();
    gfx_target(NULL);
}

void welcome_run(const char *board, const char *version, const char *clocks) {
    theme_load_palette();
    gfx_target(ui_bg);
    gfx_fill(0, 0, GFX_W, GFX_H, C_BG);
    /* the version, the board and its clocks, and the author, small, at the foot */
    char foot[96];
    snprintf(foot, sizeof foot, "v%s  \xC2\xB7  %s  \xC2\xB7  %s", version, board, clocks);
    text_level_max(8);
    text_draw_center(&font_small, GFX_W / 2, 436, foot, RAMP_TEXT);
    text_draw_center(&font_small, GFX_W / 2, 456, "\xC2\xA9 2025-2026 Mikhail Matveev, https://rh1.tech", RAMP_TEXT);
    text_level_max(15);
    gfx_target(NULL);
    memcpy(ui_back, ui_bg, GFX_W * GFX_H);
    ui_show(0);
    ui_present();
    stars_init();
    ph[0] = ph[1] = 0;

    uint8_t *fb = ui_hal_fb();
    const int letters = 8, landed = (letters - 1) * STAGGER + DROP;
    ui_input_flush();
    bool done = false;
    for (int f = 0; f < 380 && !done; f++) {
        if (f < 12) ui_show(ui_ease_io(f + 1, 12));   /* the page comes up */
        if (ui_input(NULL)) done = true;
        tune_frame(f);

        bool logo_dirty = f <= landed;
        if (logo_dirty) draw_logo(f);
        /* the bar under it grows from the middle, then the tag line fades up */
        int bar = f - landed;
        bool bar_dirty = bar >= 0 && bar <= 20;
        if (bar_dirty) {
            gfx_target(ui_back);
            int w = ui_ease(bar, 20, GFX_W / 2 - 24);   /* to the screens' 24-pixel margins */
            gfx_fill(GFX_W / 2 - w, BAR_Y, 2 * w, 4, C_RED);
            if (bar >= 6) {
                text_level_max(1 + (bar - 6) * 14 / 14);
                gfx_fill(0, TAG_Y - 16, GFX_W, 24, C_BG);
                text_draw_center(&font_bold, GFX_W / 2, TAG_Y, "THE NES EMULATOR FOR FRANK BOARDS", RAMP_MUTED);
                text_level_max(15);
            }
            gfx_target(NULL);
        }
        /* PRESS START blinks, once the rest is there */
        int blink = f - landed - 30;
        bool press_dirty = blink >= 0 && blink % 32 == 0;
        if (press_dirty) {
            gfx_target(ui_back);
            gfx_fill(0, PRESS_Y - 4, GFX_W, 30, C_BG);
            if ((blink / 32) % 2 == 0)
                pix_draw_center(GFX_W / 2, PRESS_Y, ui_hal_kbd_hints() ? "PRESS ENTER" : "PRESS START", 3, 0, red_rows,
                                C_BLACK);
            gfx_target(NULL);
        }

        ui_hal_wait_vblank();
        if (logo_dirty) ui_copy_rect(LOGO_RECT);
        if (bar_dirty) ui_copy_rect(0, BAR_Y, 640, TAG_Y + 10 - BAR_Y);
        if (press_dirty) ui_copy_rect(0, PRESS_Y - 4, 640, 30);
        stars_step(fb);
    }
    int16_t quiet[735] = {0};
    ui_hal_audio(quiet, 735);
    ui_fade_out(16);
}

/*
 * frank-nes — the menus' machine (src/ui/ui_hal.h) on the board: the
 * screen arena of nes_video, frank-sdk's PSRAM heap and input.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <string.h>

#include "frank/input.h"
#include "frank/platform.h"
#include "frank/video.h"
#include "nes_audio.h"
#include "nes_input.h"
#include "nes_video.h"
#include "pico/stdlib.h"
#include "ui_core.h"

uint8_t *ui_hal_fb(void) { return nes_video_arena(); }

void ui_hal_wait_vblank(void) {
    frank_watchdog_feed();   /* a menu's loop is the main loop while it is shown */
    frank_crumb_tick();
    frank_console_poll(NULL, NULL);
    nes_video_wait_vblank();
}

void ui_hal_palette(const uint32_t *rgb) {
    static uint8_t pal[256][3];
    for (int i = 0; i < 256; i++) {
        pal[i][0] = (uint8_t)(rgb[i] >> 16);
        pal[i][1] = (uint8_t)(rgb[i] >> 8);
        pal[i][2] = (uint8_t)rgb[i];
    }
    nes_video_set_ui_palette((const uint8_t (*)[3])pal);
}

uint32_t ui_hal_quantize(uint32_t c) {
    bool pio = !strcmp(frank_video_backend(), "pio");
    uint32_t out = 0;
    for (int sh = 0; sh <= 16; sh += 8) {
        int v = (c >> sh) & 255;
        v = pio ? ui_balanced_level(v) : (v >> 3) * 255 / 31;
        out |= (uint32_t)v << sh;
    }
    return out;
}

void *ui_hal_alloc(size_t n) { return frank_psram_malloc(n); }

void ui_hal_audio(const int16_t *s, int n) { nes_audio_push(s, n); }

uint32_t ui_hal_ms(void) { return to_ms_since_boot(get_absolute_time()); }

#define KEY_BACKSPACE 0x2A
#define KEY_PGUP 0x4B
#define KEY_PGDN 0x4E

/* the device a button was last pressed on: 0 none yet, 1 a pad, 2 a keyboard */
static int last_dev;

bool ui_hal_text_crisp(void) { return !strcmp(frank_video_backend(), "composite"); }

bool ui_hal_kbd_hints(void) {
    if (last_dev) return last_dev == 2;
    return frank_input_keyboard() != FRANK_KBD_NONE;
}

uint32_t ui_hal_buttons(void) {
    frank_input_poll();
    nes_audio_dvi_check();   /* DEL at power-on: the sound setting back to Board */
    const uint32_t pads = frank_input_pad(0) | frank_input_pad(1);
    const uint32_t p = pads | nes_input_injected();
    uint32_t b = 0, k = 0;   /* k: what the keyboard gives */
    if (frank_input_key_held(KEY_UP)) k |= UI_BTN_UP;
    if (frank_input_key_held(KEY_DOWN)) k |= UI_BTN_DOWN;
    if (frank_input_key_held(KEY_LEFT)) k |= UI_BTN_LEFT;
    if (frank_input_key_held(KEY_RIGHT)) k |= UI_BTN_RIGHT;
    if (frank_input_key_held(KEY_ENTER) || frank_input_key_held(KEY_X)) k |= UI_BTN_A;
    if (frank_input_key_held(KEY_ESC) || frank_input_key_held(KEY_BACKSPACE) || frank_input_key_held(KEY_Z))
        k |= UI_BTN_B;
    if (frank_input_key_held(KEY_TAB)) k |= UI_BTN_SELECT;
    if (frank_input_key_held(KEY_PGUP)) k |= UI_BTN_L;
    if (frank_input_key_held(KEY_PGDN)) k |= UI_BTN_R;
    if (frank_input_key_held(KEY_F12)) k |= UI_BTN_MENU;
    if (p & FRANK_PAD_UP) b |= UI_BTN_UP;
    if (p & FRANK_PAD_DOWN) b |= UI_BTN_DOWN;
    if (p & FRANK_PAD_LEFT) b |= UI_BTN_LEFT;
    if (p & FRANK_PAD_RIGHT) b |= UI_BTN_RIGHT;
    /* by position: A is the right face button on a Nintendo pad */
    if (p & FRANK_PAD_EAST) b |= UI_BTN_A;
    if (p & FRANK_PAD_SOUTH) b |= UI_BTN_B;
    if (p & FRANK_PAD_START) b |= UI_BTN_START;
    if (p & FRANK_PAD_SELECT) b |= UI_BTN_SELECT;
    if (p & FRANK_PAD_L1) b |= UI_BTN_L;
    if (p & FRANK_PAD_R1) b |= UI_BTN_R;
    if ((p & (FRANK_PAD_SELECT | FRANK_PAD_START)) == (FRANK_PAD_SELECT | FRANK_PAD_START) || (p & FRANK_PAD_HOME))
        b |= UI_BTN_MENU;
    /* the hints follow the device a button was last pressed on */
    static uint32_t pads_was, k_was;
    if (pads & ~pads_was) last_dev = 1;
    if (k & ~k_was) last_dev = 2;
    pads_was = pads, k_was = k;
    return b | k;
}

uint32_t ui_hal_pad_raw(int dev, int port) { return nes_input_raw(dev, port); }

bool ui_hal_key_held(uint8_t key) { return frank_input_key_held(key); }

static int key_pending;   /* a key ui_hal_char saw that was no character */

int ui_hal_key_pressed(void) {
    int k = key_pending;
    key_pending = 0;
    frank_key_t ev;
    while (!k && frank_input_key(&ev))
        if (ev.down) k = ev.key, last_dev = 2;
    return k;
}

int ui_hal_char(void) {
    frank_key_t k;
    while (frank_input_key(&k)) {
        if (!k.down) continue;
        last_dev = 2;
        bool shift = k.modifiers & 0x22;
        if (k.key >= 0x04 && k.key <= 0x1D) return (shift ? 'A' : 'a') + (k.key - 0x04);
        if (k.key >= 0x1E && k.key <= 0x26) return '1' + (k.key - 0x1E);
        if (k.key == 0x27) return '0';
        if (k.key == KEY_SPACE) return ' ';
        if (k.key == 0x2D) return '-';
        if (k.key == 0x37) return '.';
        key_pending = k.key;
    }
    return 0;
}

/*
 * frank-nes — pads and keyboard to the NES controller bits, through the
 * settings: each input (the NES ports, each USB pad, the keyboards) belongs
 * to a player (g_set.player) and goes through its kind's mapping
 * (g_set.map), turbo A/B pressing at the turbo rate while held.
 *
 * frank-sdk gives every pad the same FRANK_PAD_* bits, by position: on a
 * NES/SNES pad B is SOUTH and A is EAST.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "nes_input.h"

#include <stdlib.h>
#include <string.h>

#include "app/settings.h"
#include "frank/input.h"
#include "frank/platform.h"
#include "pico/stdlib.h"

/* ---- presses from the console (frank-ecat's "~C k NAME~"): each held
 * 100 ms, the next 80 ms after its release ---- */

#define INJECT_MAX 32
static uint32_t inject_q[INJECT_MAX];
static uint16_t inject_ms[INJECT_MAX];   /* how long each is held */
static int inject_head, inject_n;
static uint32_t inject_now;   /* the bits held by the console now */
static uint64_t inject_next;
static bool inject_down;

static void cmd_k(const char *a) {
    static const struct { const char *name; uint32_t bit; } names[] = {
        {"up", FRANK_PAD_UP}, {"down", FRANK_PAD_DOWN}, {"left", FRANK_PAD_LEFT}, {"right", FRANK_PAD_RIGHT},
        {"a", FRANK_PAD_EAST}, {"b", FRANK_PAD_SOUTH}, {"x", FRANK_PAD_NORTH}, {"y", FRANK_PAD_WEST},
        {"l", FRANK_PAD_L1}, {"r", FRANK_PAD_R1}, {"start", FRANK_PAD_START}, {"select", FRANK_PAD_SELECT},
    };
    /* "a", "down down a", "start+select", "a:2000" (held 2 s) */
    char buf[96];
    strncpy(buf, a, sizeof buf - 1);
    buf[sizeof buf - 1] = 0;
    char *save = NULL;
    for (char *w = strtok_r(buf, " ", &save); w; w = strtok_r(NULL, " ", &save)) {
        uint32_t bits = 0;
        int ms = 100;
        char *colon = strchr(w, ':');
        if (colon) *colon = 0, ms = atoi(colon + 1);
        char *s2 = NULL;
        for (char *p = strtok_r(w, "+", &s2); p; p = strtok_r(NULL, "+", &s2))
            for (unsigned i = 0; i < sizeof names / sizeof names[0]; i++)
                if (!strcmp(p, names[i].name)) bits |= names[i].bit;
        if (bits && inject_n < INJECT_MAX) {
            int at = (inject_head + inject_n++) % INJECT_MAX;
            inject_q[at] = bits;
            inject_ms[at] = (uint16_t)(ms < 20 ? 20 : ms > 10000 ? 10000 : ms);
        }
    }
}

static void inject_pump(void) {
    static bool added;
    if (!added) {
        frank_console_add("k", cmd_k, "NAME...: press pad buttons (up down left right a b x y l r start select; a+b)");
        added = true;
    }
    uint64_t t = time_us_64();
    if (t < inject_next) return;
    if (inject_down) {
        inject_now = 0;
        inject_down = false;
        inject_next = t + 80000;
    } else if (inject_n) {
        inject_now = inject_q[inject_head];
        inject_next = t + inject_ms[inject_head] * 1000ull;
        inject_head = (inject_head + 1) % INJECT_MAX;
        inject_n--;
        inject_down = true;
    }
}

uint32_t nes_input_injected(void) {
    inject_pump();
    return inject_now;
}

static const int map_bit[MAP_COUNT] = {NES_A, NES_B, NES_SELECT, NES_START, NES_UP, NES_DOWN, NES_LEFT, NES_RIGHT,
                                       NES_A, NES_B};

uint32_t nes_input_raw(int dev, int port) {
    switch (dev) {
    case DEV_PAD: return frank_input_pad_nes(port) | (port == 0 ? nes_input_injected() : 0);
    case DEV_USB: return port < 0 ? frank_input_pad_usb() : frank_input_pad_usb_n(port);   /* -1: every pad */
    default: return 0;
    }
}

bool nes_input_held(int dev, int port, uint8_t m) {
    if (m == MAP_NONE) return false;
    if (dev == DEV_KBD) return frank_input_key_held(m);
    return (nes_input_raw(dev, port) >> m) & 1;
}

/* a device's NES buttons; *turbo gets the turbo buttons held */
static int device_bits(int dev, int port, int *turbo) {
    int j = 0;
    for (int i = 0; i < MAP_COUNT; i++) {
        if (!nes_input_held(dev, port, g_set.map[dev][i])) continue;
        if (i >= MAP_TURBO_A) *turbo |= map_bit[i];
        else j |= map_bit[i];
    }
    return j;
}

/* ---- the menus' presses kept from the game ---- */

/* After a menu and at a game's start nothing reaches the game until every
 * input is let go (2 s at most: a pad whose stick drifts) */
static bool hold;
static uint32_t hold_since;

/* Select and Start reach the game SS_WAIT frames late: pressed together
 * they open the menu, and the game must not see the one pressed first. A
 * tap shorter than the wait reaches it after its release. */
#define SS_WAIT 5
static uint8_t ss_frames[2], ss_late[2];
static int ss_bits[2];

void nes_input_hold(void) {
    hold = true;
    hold_since = to_ms_since_boot(get_absolute_time());
    memset(ss_frames, 0, sizeof ss_frames);
    memset(ss_late, 0, sizeof ss_late);
    memset(ss_bits, 0, sizeof ss_bits);
}

static bool any_held(void) {
    if (nes_input_raw(DEV_PAD, 0) | nes_input_raw(DEV_PAD, 1) | nes_input_raw(DEV_USB, -1)) return true;
    if (nes_input_menu_combo()) return true;
    for (int i = 0; i < MAP_COUNT; i++)
        if (nes_input_held(DEV_KBD, 0, g_set.map[DEV_KBD][i])) return true;
    return false;
}

static int select_start_late(int n, int j) {
    const int ss = j & (NES_SELECT | NES_START);
    j &= ~(NES_SELECT | NES_START);
    if (ss) {
        ss_bits[n] |= ss;
        if (ss_frames[n] < 255) ss_frames[n]++;
        if (ss_frames[n] > SS_WAIT) j |= ss;
    } else {
        if (ss_frames[n] && ss_frames[n] <= SS_WAIT) ss_late[n] = 4;   /* a tap: 4 frames, now */
        ss_frames[n] = 0;
        if (ss_late[n]) ss_late[n]--, j |= ss_bits[n];
        else ss_bits[n] = 0;
    }
    return j;
}

int nes_input_player(int n, uint32_t frame) {
    const uint8_t me = (uint8_t)(PLAYER_1 + n);
    int j = 0, turbo = 0;
    if (hold) {
        if (any_held() && to_ms_since_boot(get_absolute_time()) - hold_since < 2000) return 0;
        hold = false;
    }
    if (g_set.player[IN_NES1] == me) j |= device_bits(DEV_PAD, 0, &turbo);
    if (g_set.player[IN_NES2] == me) j |= device_bits(DEV_PAD, 1, &turbo);
    for (int u = 0; u < IN_USB_PADS; u++)
        if (g_set.player[IN_USB1 + u] == me) j |= device_bits(DEV_USB, u, &turbo);
    if (g_set.player[IN_KBD] == me) j |= device_bits(DEV_KBD, 0, &turbo);
    /* turbo: pressed for half of each period, at 10, 15 or 30 presses a
     * second, each button at its own rate; off: held like the button itself */
    static const uint8_t half[TURBO_COUNT] = {0, 3, 2, 1};
    const uint8_t rate[2] = {g_set.turbo_a, g_set.turbo_b};
    const int bit[2] = {NES_A, NES_B};
    for (int t = 0; t < 2; t++)
        if ((turbo & bit[t]) && (rate[t] == TURBO_OFF || (frame / half[rate[t]]) % 2 == 0)) j |= bit[t];
    /* a D-pad cannot press opposite directions; some games crash on it */
    if ((j & (NES_UP | NES_DOWN)) == (NES_UP | NES_DOWN)) j &= ~(NES_UP | NES_DOWN);
    if ((j & (NES_LEFT | NES_RIGHT)) == (NES_LEFT | NES_RIGHT)) j &= ~(NES_LEFT | NES_RIGHT);
    return select_start_late(n, j);
}

bool nes_input_menu_combo(void) {
    /* Select + Start on any pad, F12 or Esc on a keyboard */
    uint32_t p = frank_input_pad(0) | frank_input_pad(1) | nes_input_injected();
    const uint32_t both = FRANK_PAD_SELECT | FRANK_PAD_START;
    return (p & both) == both || (p & FRANK_PAD_HOME) || frank_input_key_held(KEY_F12) ||
           frank_input_key_held(KEY_ESC);
}

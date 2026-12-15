/*
 * frank-nes — the settings: defaults and names (settings_io.c reads and
 * writes them)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "settings.h"

#include <string.h>

settings_t g_set;

const char *const set_palette_names[PAL_COUNT] = {"NES", "FirebrandX", "Wavebeam", "Composite", "NES Classic",
                                                 "PVM monitor", "Sony TV", "RGB (arcade)", "YUV", "PAL", "Custom"};
const char *const set_overscan_names[OVERSCAN_COUNT] = {"Off", "8 pixels", "16 pixels"};
const char *const set_crt_names[CRT_COUNT] = {"Off", "Scanlines", "Scanlines + grille"};
const char *const set_cpu_names[CPU_COUNT] = {"252 MHz", "378 MHz", "504 MHz"};
const char *const set_psram_names[PSRAM_STEPS] = {"66 MHz", "84 MHz", "100 MHz", "133 MHz", "168 MHz"};
const char *const set_flash_names[FLASH_STEPS] = {"66 MHz", "84 MHz", "100 MHz", "126 MHz"};
const uint16_t set_cpu_mhz[CPU_COUNT] = {252, 378, 504};
const uint16_t set_psram_mhz[PSRAM_STEPS] = {66, 84, 100, 133, 168};
const uint16_t set_flash_mhz[FLASH_STEPS] = {66, 84, 100, 126};
const char *const set_aout_names[AOUT_COUNT] = {"Board", "HDMI", "I2S", "PWM", "PCM5122", "Off"};
const char *const set_region_names[REGION_COUNT] = {"NTSC (60 Hz)", "Dendy (50 Hz)"};
const char *const set_turbo_names[TURBO_COUNT] = {"Off", "10 per second", "15 per second", "30 per second"};
const char *const set_eq_names[6] = {"NES", "Famicom", "TV", "Flat", "Crisp", "Tinny"};
const char *const set_player_names[PLAYER_COUNT] = {"Off", "Player 1", "Player 2"};
const char *const set_input_names[IN_COUNT] = {"NES port 1", "NES port 2", "USB pad 1", "USB pad 2",
                                               "USB pad 3", "USB pad 4", "Keyboard"};
const char *const set_input_keys[IN_COUNT] = {"player_nes1", "player_nes2", "player_usb1", "player_usb2",
                                              "player_usb3", "player_usb4", "player_keyboard"};
const char *const set_map_names[MAP_COUNT] = {"A", "B", "Select", "Start", "Up", "Down", "Left", "Right",
                                              "Turbo A", "Turbo B"};

/* FRANK_PAD_* bit numbers (frank/input.h) */
enum { P_UP, P_DOWN, P_LEFT, P_RIGHT, P_SOUTH, P_EAST, P_WEST, P_NORTH, P_L1, P_R1, P_L2, P_R2,
       P_START, P_SELECT };

void settings_default_map(int dev) {
    static const uint8_t pad[MAP_COUNT] = {P_EAST, P_SOUTH, P_SELECT, P_START, P_UP, P_DOWN, P_LEFT, P_RIGHT,
                                           P_NORTH, P_WEST};
    /* HID usages: X, Z, Tab, Enter, the arrows, S, A */
    static const uint8_t kbd[MAP_COUNT] = {0x1B, 0x1D, 0x2B, 0x28, 0x52, 0x51, 0x50, 0x4F, 0x16, 0x04};
    memcpy(g_set.map[dev], dev == DEV_KBD ? kbd : pad, MAP_COUNT);
}

void settings_defaults(void) {
    memset(&g_set, 0, sizeof g_set);
    g_set.palette = PAL_NES;
    g_set.overscan = OVERSCAN_8;
    g_set.sprite_limit = 1;
    g_set.crt = CRT_OFF;
    g_set.crt_strength = 5;
    g_set.audio_out = AOUT_AUTO;   /* the board's own: the picture plain DVI, which every display shows */
    g_set.volume = 10;
    g_set.region = REGION_NTSC;
    g_set.welcome = 1;
    g_set.turbo_a = g_set.turbo_b = TURBO_15;
    g_set.bg_layer = 1;
    g_set.cpu = CPU_504;   /* tried at every start; a start that fails drops to NES_CPU_SAFE (speed.c) */
    /* PSRAM and flash: 66 MHz, the first steps */
    memset(g_set.channel, 1, sizeof g_set.channel);
    g_set.expansion = 1;
    static const uint8_t players[IN_COUNT] = {PLAYER_1, PLAYER_2, PLAYER_1, PLAYER_2, PLAYER_1, PLAYER_2, PLAYER_1};
    memcpy(g_set.player, players, sizeof players);
    for (int d = 0; d < DEV_COUNT; d++) settings_default_map(d);
    strcpy(g_set.last_dir, "/nes");
}

/*
 * frank-nes — the settings, kept in /nes/.settings (key = value lines; the
 * keys murmnes used keep their meaning).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define SETTINGS_PATH "/nes/.settings"

enum { PAL_NES, PAL_FIREBRANDX, PAL_WAVEBEAM, PAL_COMPOSITE, PAL_NES_CLASSIC, PAL_PVM, PAL_SONY, PAL_RGB, PAL_YUV,
       PAL_PAL, PAL_CUSTOM, PAL_COUNT };   /* custom: /nes/palettes/custom.pal */
enum { OVERSCAN_OFF, OVERSCAN_8, OVERSCAN_16, OVERSCAN_COUNT };
enum { CRT_OFF, CRT_SCANLINES, CRT_GRILLE, CRT_COUNT };
/* AUTO: the board's own (DAC, HAT, PWM; HDMI only on a board with none), the
 * default: the picture is plain DVI then (frank-sdk). HAT: a PCM5122 DAC HAT */
enum { AOUT_AUTO, AOUT_HDMI, AOUT_I2S, AOUT_PWM, AOUT_HAT, AOUT_OFF, AOUT_COUNT };
enum { REGION_NTSC, REGION_DENDY, REGION_COUNT };
enum { TURBO_OFF, TURBO_10, TURBO_15, TURBO_30, TURBO_COUNT };
/* the clocks offered: CPU, and the PSRAM's and the flash's at most (the
 * board's own top speed being the last offered) */
enum { CPU_252, CPU_378, CPU_504, CPU_COUNT };
#ifndef NES_CPU_SAFE
#define NES_CPU_SAFE CPU_252   /* the image's own clock, the one a failed start falls back to
                                  (CMakeLists.txt: 378 with PIO HDMI) */
#endif
#ifndef NES_CPU_FIXED
#define NES_CPU_FIXED 0   /* 1: the CPU clock cannot change (composite) */
#endif
#define PSRAM_STEPS 5   /* 66 84 100 133 168 */
#define FLASH_STEPS 4   /* 66 84 100 126 */
enum { CH_PULSE1, CH_PULSE2, CH_TRIANGLE, CH_NOISE, CH_DMC, CH_COUNT };   /* the 2A03's sound channels */
/* the inputs, each given to a player: the NES ports, the USB pads in the
 * order they were connected, the keyboards (all of them as one) */
enum { IN_NES1, IN_NES2, IN_USB1, IN_USB2, IN_USB3, IN_USB4, IN_KBD, IN_COUNT };
#define IN_USB_PADS 4
enum { PLAYER_OFF, PLAYER_1, PLAYER_2, PLAYER_COUNT };

/* the NES side of a mapping: what each mapped input presses */
enum { MAP_A, MAP_B, MAP_SELECT, MAP_START, MAP_UP, MAP_DOWN, MAP_LEFT, MAP_RIGHT,
       MAP_TURBO_A, MAP_TURBO_B, MAP_COUNT };
/* the devices that have a mapping of their own */
enum { DEV_PAD, DEV_USB, DEV_KBD, DEV_COUNT };   /* NES/SNES ports, the USB pad, keyboards */
#define MAP_NONE 0xFF

typedef struct {
    /* picture */
    uint8_t palette, overscan, sprite_limit;
    uint8_t crt, crt_strength;   /* CRT_*; how dark the scanlines are, 0..10 */
    uint8_t bg_layer;            /* the background drawn (off: the sprites alone) */
    /* sound */
    uint8_t audio_out, volume, audio_eq, lowpass;   /* volume 0..10 */
    uint8_t channel[CH_COUNT];   /* each channel heard */
    uint8_t expansion;           /* the cartridge's sound chip heard (VRC6, VRC7, MMC5, N163, FME-7) */
    /* system */
    uint8_t region, welcome;
    uint8_t cpu, psram, flash;   /* CPU_*, steps of set_psram_mhz / set_flash_mhz: from the next start */
    /* controls */
    uint8_t turbo_a, turbo_b;   /* TURBO_*: how fast Turbo A and Turbo B press */
    uint8_t player[IN_COUNT];   /* PLAYER_*: whose buttons each input presses */
    /* map[dev][MAP_*]: pads a FRANK_PAD_* bit number (0..16), keyboards a
     * HID usage; MAP_NONE: nothing */
    uint8_t map[DEV_COUNT][MAP_COUNT];
    /* the browser: where it was */
    char last_dir[256];
    char last_file[128];
} settings_t;

extern settings_t g_set;

void settings_defaults(void);
/* the default mapping of one device */
void settings_default_map(int dev);
void settings_load(void);
/* true when the card took it */
bool settings_save(void);
/* One "key = value" line of the settings file (a game's overrides use the
 * same keys); true if it set something */
bool settings_apply_line(char *line);

extern const char *const set_palette_names[PAL_COUNT];
extern const char *const set_overscan_names[OVERSCAN_COUNT];
extern const char *const set_crt_names[CRT_COUNT];
extern const char *const set_aout_names[AOUT_COUNT];
extern const char *const set_region_names[REGION_COUNT];
extern const char *const set_turbo_names[TURBO_COUNT];
extern const char *const set_eq_names[6];
extern const char *const set_cpu_names[CPU_COUNT];
extern const char *const set_psram_names[PSRAM_STEPS];
extern const char *const set_flash_names[FLASH_STEPS];
extern const uint16_t set_cpu_mhz[CPU_COUNT], set_psram_mhz[PSRAM_STEPS], set_flash_mhz[FLASH_STEPS];
extern const char *const set_map_names[MAP_COUNT];   /* "A", "B", "Select" ... */
extern const char *const set_player_names[PLAYER_COUNT];
extern const char *const set_input_names[IN_COUNT];   /* "NES port 1" ... */
extern const char *const set_input_keys[IN_COUNT];    /* their keys in the file */

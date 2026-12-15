/*
 * frank-nes — the clocks chosen in Settings (CPU, PSRAM, flash): put to work
 * at the start, with a way back when they do not work.
 *
 * The image starts every board at 252 / 66 / 66 MHz, 378 with the PIO HDMI
 * back-end (CMakeLists.txt): the safe clocks. The settings' default is
 * 504 / 66 / 66, so a board runs at 504 unless it cannot.
 * speed_apply(), once the settings are read and before the video, the sound
 * and core 1, moves to the chosen clocks (frank-dev's player and memspeed)
 * and tests the PSRAM. A failed test goes back to the defaults; so does the
 * next start after one that never got to speed_boot_done() (a hang: the
 * watchdog restarted it). Either way the settings are saved with the
 * defaults.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>

/* the settings are read, the watchdog runs: the chosen clocks */
void speed_apply(void);
/* the start went through with them */
void speed_boot_done(void);
/* "504 MHz / 168 MHz / 84 MHz": the clocks now (CPU, PSRAM, flash) */
void speed_text(char *out, size_t n);
/* the memory clock steps the board can take (the settings' choices) */
int speed_psram_steps(void);
int speed_flash_steps(void);
/* the CPU clock cannot change (composite: 504 MHz only) */
bool speed_cpu_fixed(void);

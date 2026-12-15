/*
 * frank-nes — the settings screen: categories on the left (Picture, Sound,
 * Controls, System), their items on the right, each changed with left and
 * right and put to work at once; saved when the screen is left.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once
#include <stdbool.h>

typedef struct {
    const char *board, *version;
    void (*apply)(void);              /* a setting changed: put it to work */
    void (*apply_audio_out)(void);    /* the sound output changed */
    bool (*aout_available)(int aout); /* AOUT_*: does this board have it */
    void (*save)(void);               /* to the card, on the way out */
    int (*input_present)(int in);     /* IN_*: 1 connected, 0 not, -1 cannot tell */
    int psram_steps, flash_steps;     /* the memory clocks the board can take (0: all) */
    bool cpu_fixed;                   /* the CPU clock shown, not changed (composite) */
} settings_ui_ctx_t;

/* Faded in, until B on the categories; faded out */
void settings_ui_run(const settings_ui_ctx_t *c);

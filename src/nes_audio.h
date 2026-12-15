/*
 * frank-nes — the game's sound to frank-sdk's audio ring.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define NES_AUDIO_RATE 44100

/* HDMI where the build has it, else the board's analog output */
void nes_audio_init(void);
/* QuickNES's mono samples, sent as stereo */
void nes_audio_push(const int16_t *s, int n);
/* 0 (silent) .. 16 (full) */
void nes_audio_set_volume(int v);
const char *nes_audio_name(void);
/* At run time: a frank_audio_out_t; false when the board has none of it */
bool nes_audio_switch(int kind);
/* counters, for the stat command */
void nes_audio_report(void);
/* After the input poll: DEL held at power-on puts the sound setting back to
 * Board, saved (the picture DVI from then on) */
void nes_audio_dvi_check(void);

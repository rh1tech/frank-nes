/*
 * frank-nes — the menu over a paused game: resume, save and load states
 * (four slots, each with a picture of the game), reset, settings, quit.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define INGAME_SLOTS 4
#define THUMB_W 128
#define THUMB_H 120

typedef struct {
    const uint8_t *shot;          /* 256 x 240 NES colour numbers (0..63): the paused game */
    int crop;                     /* pixels the overscan setting cuts off each side */
    const uint8_t (*nes_rgb)[3];  /* the 64 NES colours as the chosen palette has them */
    const char *title;            /* the game's name */
    /* a slot's picture (THUMB_W x THUMB_H colour numbers); false: empty slot */
    bool (*slot_thumb)(int slot, uint8_t *thumb);
    bool (*save)(int slot);       /* the state and its picture (from shot) */
    bool (*load)(int slot);
} ingame_ctx_t;

typedef enum { IG_RESUME, IG_RESET, IG_SETTINGS, IG_QUIT } ig_result_t;

/* Shown over the paused game (the screen in its 640x480 mode), until one
 * of those is chosen; faded out. A state saved or loaded resumes the game. */
ig_result_t ingame_menu(const ingame_ctx_t *c);

/* shot halved: a slot's picture */
void ingame_make_thumb(const uint8_t *shot, uint8_t *thumb);

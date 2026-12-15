/*
 * frank-nes — the ROM browser: any folder of the card, folders first, then
 * the .nes files; the chosen game's box art and facts beside the list.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once
#include <stddef.h>

#include <stdbool.h>

typedef enum { BROWSER_PLAY, BROWSER_SETTINGS, BROWSER_INTERRUPTED } browser_result_t;

/* Shows the browser (faded in) where it was last, or at g_set.last_dir,
 * until a ROM is chosen (BROWSER_PLAY, its path in path), Start is pressed
 * (BROWSER_SETTINGS) or interrupted() says so (BROWSER_INTERRUPTED: a ROM
 * asked for from the console); faded out each way. */
browser_result_t browser_run(char *path, size_t n, const char *board, const char *version,
                             bool (*interrupted)(void));

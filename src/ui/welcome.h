/*
 * frank-nes — the welcome screen: the FRANK NES letters drop in to a little
 * square-wave tune over drifting stars, then PRESS START blinks.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

/* Until a button or about six seconds; faded out */
/* clocks: "504 MHz / 168 MHz / 84 MHz" (CPU, PSRAM, flash) */
void welcome_run(const char *board, const char *version, const char *clocks);

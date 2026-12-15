/*
 * frank-nes — the button mapping: an NES pad drawn with what is pressed on
 * it lit, a device's mapping beside it, each NES button changed by pressing
 * the new one.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

/* Faded in, until B; faded out. Changes go to g_set at once. */
void padview_run(const char *board, const char *version);

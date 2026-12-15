/*
 * frank-nes — the browser's look with made-up entries, for bring-up on the
 * board (~C ui~) and on the desktop (tools/host_render). Goes once the real
 * browser is in.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once
#include "art.h"

/* The browser with entry sel chosen; art and xml (a metadata descr file's
 * text) for it, or NULL. Drawn on the screen, its palette shown. */
void ui_demo_browser(const art_t *art, const char *xml, int sel);

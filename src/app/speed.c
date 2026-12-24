/*
 * frank-nes — the clocks (see speed.h)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "speed.h"

#include <stdio.h>
#include <stdlib.h>

#include "app/settings.h"
#include "frank/clocks.h"
#include "frank/platform.h"
#include "frank/psram.h"
#include "hardware/clocks.h"
#include "hardware/structs/qmi.h"
#include "hardware/sync.h"
#include "hardware/vreg.h"
#include "hardware/watchdog.h"
#include "hardware/xip_cache.h"

/* watchdog scratch 3: frank-sdk keeps 0, 5 and 6, the boot ROM 4..7 after a
 * reset into BOOTSEL only; it lives through the watchdog's restart */
#define SCRATCH 3
#define TRYING 0x4E530001u   /* "NS": chosen clocks, the start not through yet */

#define TEST_BYTES (256u * 1024u)

/* the image's own clocks, the safe ones: FRANK_CPU_MHZ (252, 378 with PIO
 * HDMI) / 66 / 66. The settings' default is 504 / 66 / 66, tried at the
 * start: a board that cannot run it drops to these. */
static bool defaults(void) { return g_set.cpu == NES_CPU_SAFE && g_set.psram == 0 && g_set.flash == 0; }

static void to_defaults(const char *why) {
    printf("clocks: %s: back to %d / 66 / 66 MHz\n", why, FRANK_CPU_MHZ);
    g_set.cpu = NES_CPU_SAFE, g_set.psram = 0, g_set.flash = 0;
    settings_save();
}

/* a pattern and its inverse over a block of the PSRAM, past the cache */
static bool psram_test(void) {
    uint32_t *buf = frank_psram_malloc(TEST_BYTES);
    if (!buf) return true;   /* nothing to test with */
    volatile uint32_t *u = (volatile uint32_t *)((uintptr_t)buf - FRANK_PSRAM_BASE + FRANK_PSRAM_NOCACHE);
    bool ok = true;
    for (uint32_t inv = 0; inv < 2 && ok; inv++) {
        for (unsigned i = 0; i < TEST_BYTES / 4; i++) u[i] = (i * 0x9E3779B9u + 0x5A5A0F0Fu) ^ -inv;
        for (unsigned i = 0; i < TEST_BYTES / 4 && ok; i++) ok = u[i] == ((i * 0x9E3779B9u + 0x5A5A0F0Fu) ^ -inv);
    }
    xip_cache_invalidate_range((uintptr_t)buf - XIP_BASE, TEST_BYTES);
    free(buf);
    return ok;
}

static void set_clocks(unsigned cpu, unsigned psram, unsigned flash) {
    const unsigned vreg = cpu >= 504 ? VREG_VOLTAGE_1_65 : cpu >= 378 ? VREG_VOLTAGE_1_50 : VREG_VOLTAGE_1_10;
    int rx = -1;   /* the rule; the board's tuned delay at its own clock and flash speed */
#if defined(FRANK_BOARD_FLASH_RXDELAY) && defined(FRANK_BOARD_FLASH_MHZ)
    if (cpu == FRANK_BOARD_CPU_MHZ && flash >= FRANK_BOARD_FLASH_MHZ) rx = FRANK_BOARD_FLASH_RXDELAY;
#endif
    xip_cache_clean_all();   /* nothing written back to the PSRAM at the new timing but new data */
    if (!frank_clocks_apply(cpu, vreg, flash, rx)) printf("clocks: %u MHz cannot be made\n", cpu);
    frank_psram_retime(psram);
    frank_console_reclock();
}

void speed_apply(void) {
    const uint32_t m = watchdog_hw->scratch[SCRATCH];
    watchdog_hw->scratch[SCRATCH] = 0;
#if NES_CPU_FIXED
    g_set.cpu = NES_CPU_SAFE;   /* composite: its clock, nothing else */
#endif
    if (defaults()) return;
    if (m == TRYING) {
        to_defaults("the last start with the chosen clocks did not finish");
        return;
    }
    /* a fixed clock is the image's own (composite 504, the one-pin composite 501) */
    const unsigned cpu = NES_CPU_FIXED ? FRANK_CPU_MHZ : set_cpu_mhz[g_set.cpu], psram = set_psram_mhz[g_set.psram], flash = set_flash_mhz[g_set.flash];
    watchdog_hw->scratch[SCRATCH] = TRYING;   /* a hang from here: the defaults next time */
    set_clocks(cpu, psram, flash);
    if (!psram_test()) {
        set_clocks(FRANK_CPU_MHZ, 66, 66);
        to_defaults("the PSRAM failed its test");
        watchdog_hw->scratch[SCRATCH] = 0;
        return;
    }
    char t[48];
    speed_text(t, sizeof t);
    printf("clocks: %s (CPU / PSRAM / flash)\n", t);
}

void speed_boot_done(void) {
    if (watchdog_hw->scratch[SCRATCH] == TRYING) watchdog_hw->scratch[SCRATCH] = 0;
}

void speed_text(char *out, size_t n) {
    const unsigned clk = clock_get_hz(clk_sys) / 1000000u;
    const unsigned pd = (qmi_hw->m[1].timing & QMI_M1_TIMING_CLKDIV_BITS) >> QMI_M1_TIMING_CLKDIV_LSB;
    const unsigned fd = (qmi_hw->m[0].timing & QMI_M0_TIMING_CLKDIV_BITS) >> QMI_M0_TIMING_CLKDIV_LSB;
    snprintf(out, n, "%u MHz / %u MHz / %u MHz", clk, pd ? clk / pd : 0, fd ? clk / fd : 0);
}

static int steps_to(const uint16_t *steps, int n, unsigned top) {
    int k = 0;
    while (k < n && steps[k] <= top) k++;
    return k ? k : 1;
}
int speed_psram_steps(void) {
#ifdef FRANK_BOARD_PSRAM_MHZ
    return steps_to(set_psram_mhz, PSRAM_STEPS, FRANK_BOARD_PSRAM_MHZ);
#else
    return PSRAM_STEPS;
#endif
}
int speed_flash_steps(void) {
#ifdef FRANK_BOARD_FLASH_MHZ
    return steps_to(set_flash_mhz, FLASH_STEPS, FRANK_BOARD_FLASH_MHZ);
#else
    return 1;
#endif
}

bool speed_cpu_fixed(void) { return NES_CPU_FIXED; }

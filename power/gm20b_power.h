/* SPDX-License-Identifier: GPL-2.0-only
 * SPDX-FileCopyrightText: 2026 steck0714
 * SPDX-FileCopyrightText: 2018 naehrwert
 * SPDX-FileCopyrightText: 2019-2020 CTCaer (hekate, GPL-2.0-only)
 * Author: steck0714 (dumped the GM20B registers and recorded the logs on a real Erista console)
 * SPDX-FileCopyrightText: 2014-2019 NVIDIA CORPORATION; 2010 Google, Inc.; 2026 ruje0504-2 (sequence follows t210_power.c, see docs/PROVENANCE.md)
 * GM20B power sequence for Erista (Tegra210 + MAX77621 GPU rail + MAX77620 GPIO6).
 * This module follows the order and values of GPL-2.0 code (see ../docs/LICENSING.md), so it is GPL-2.0-only.
 * Linking it into a program makes that program subject to the GPL; the rest of this repository (include/, src/)
 * is MIT and does not need it. */
#ifndef GM20B_POWER_H
#define GM20B_POWER_H

#include "gm20b.h"
#include "gm20b_power_regs.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Everything needed to put the power state back. Filled by gm20b_power_probe(). */
typedef struct gm20b_saved {
    uint8_t  vout, dvs, ctrl1, ctrl2, gpio6;
    uint32_t clk_enb_x, pllp_out5;
    int      stage;             /* how far power-on got: 0 = untouched, 7 = fully on */
} gm20b_saved;

/* Read-only: checks that this is a T210 with the GPU idle and the rail as measured. Fills *saved. */
gm20b_status gm20b_power_probe(const gm20b_io *io, gm20b_saved *saved);
/* Powers the GPU and reads BOOT_0. On any failure everything is rolled back before returning. */
gm20b_status gm20b_power_on(const gm20b_io *io, gm20b_saved *saved, uint32_t *boot0);
/* Clamp, reset, clocks, PLL and rail back to what they were. Keeps going after a failure, and tries the whole
 * restore up to three times. If it returns GM20B_ERR_RESTORE_FAILED, saved->stage is kept so that calling it again retries. */
gm20b_status gm20b_power_off(const gm20b_io *io, gm20b_saved *saved);

#ifdef __cplusplus
}
#endif

#endif

/* SPDX-License-Identifier: GPL-2.0-only
 * SPDX-FileCopyrightText: 2026 steck0714
 * Author: steck0714 (dumped the GM20B registers and recorded the logs on a real Erista console)
 * ERISTA (Tegra210) only. The run modes shared by every front end (UEFI, Linux, Windows). Same ladder as GpuPing, each mode includes the
 * one before it, so a hang or a refusal shows exactly how far things got. Links power/, hence GPL-2.0-only. */
#ifndef GM20B_TOOL_H
#define GM20B_TOOL_H

#include "gm20b.h"

#ifdef __cplusplus
extern "C" {
#endif

enum gm20b_mode {
    GM20B_MODE_DRY = 0,     /* checks only; changes nothing */
    GM20B_MODE_GO,          /* power on, read BOOT_0, power off */
    GM20B_MODE_INFO,        /* go + read-only inventory (PMC_ENABLE, PTOP) */
    GM20B_MODE_FALCON,      /* info + our program on the PMU Falcon */
    GM20B_MODE_DUMP,        /* falcon + log registers of PMC / PMU / FECS / GPCCS (no code memory) */
    GM20B_MODE_FECS,        /* info + our program on FECS and GPCCS (GPCCS is expected NOT to answer without ring) */
    GM20B_MODE_RING,        /* info + ring init, then as fecs: both FECS and GPCCS answer */
    GM20B_MODE_MMIO,        /* info + ring init, then FECS / GPCCS reach GPU registers through the Falcon MMIO window */
    GM20B_MODE_SURVEY,      /* info + ring init, then a read-only scan of the GPU register blocks (PMC_ENABLE is put back) */
    GM20B_MODE_SOC          /* read-only look at display / DSI / Host1x / MC / power gates / clocks; the GPU is NOT powered */
};

/* Returns the mode for "dry", "go", "info", "falcon", "dump", "fecs", "ring", "mmio", "survey", "soc", or -1. */
int gm20b_mode_from_name(const char *name);
const char *gm20b_mode_name(int mode);

/* Runs one mode. Always puts the power state back before returning. *boot0 is 0 unless the GPU was powered.
 * The result is also logged as "RESULT: <status name>" with BOOT_0 as the value
 * (a successful dry run is logged as "RESULT: CHECKS_PASSED (dry run)", the return value is still GM20B_OK). */
gm20b_status gm20b_tool_run(const gm20b_io *io, int mode, uint32_t *boot0);

/* gm20b_mmio.c: run tools/falcon_mmio.asm on a Falcon and log, for each entry, what the Falcon got and what the host
 * reads directly. cmd = register offset from BAR0, | GM20B_MMIO_WRITE for a write of .value. GR engine must be
 * reachable (this enables PMC_ENABLE.GR itself and restores it). Needs the ring for GPCCS. */
#define GM20B_MMIO_WRITE   0x40000000u
#define GM20B_MMIO_MAX_OPS 64u
typedef struct gm20b_mmio_op { uint32_t cmd, value; } gm20b_mmio_op;
/* GM20B_OK if the program finished every entry, no access was still pending, and its I[] self check (own CAPS) matched the host's read. */
gm20b_status gm20b_falcon_mmio(const gm20b_io *io, uint32_t base, const gm20b_mmio_op *ops, uint32_t n);

#ifdef __cplusplus
}
#endif

#endif

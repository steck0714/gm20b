/* SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 steck0714
 * Author: steck0714 (dumped the GM20B registers and recorded the logs on a real Erista console)
 * GM20B (Tegra210 GPU) register map: only registers that have been touched on real hardware.
 * Tag meaning:
 *   [HW]   read or written on real hardware with a result, in the GpuPing 0.7 (2026-12-13) / 0.8 (2026-12-19) logs (Erista)
 *   [REF]  in the public nouveau / envytools documentation, but not verified on hardware in this repository
 */
#ifndef GM20B_REGS_H
#define GM20B_REGS_H

/* ---- GPU registers (offsets from BAR0) ------------------------------------------------ */
#define GM20B_BAR0          0x57000000u   /* [HW] */
#define GM20B_BOOT_0        0x000000u     /* [HW] 0x12B000A1 on the measured console */
#define GM20B_BOOT_0_ID     0x12bu        /*        (BOOT_0 >> 20) == 0x12b -> GM20B */
#define GM20B_PMC_ENABLE    0x000200u     /* [HW] 0xC0012020 after power-on */
#define GM20B_PMC_ENABLE_GR  (1u << 12)   /* [HW] */
#define GM20B_PMC_ENABLE_PMU (1u << 13)   /* [HW] */
#define GM20B_PMC_ENABLE_CE2 (1u << 21)  /* [HW] PTOP: copy engine 2 reset bit; it sticks in PMC_ENABLE (GpuPing 0.9.3), but the CE2 registers still read errors */
#define GM20B_PMC_ENABLE_PFIFO (1u << 8)  /* [HW] enabling it made part of PFIFO readable (GpuPing 0.9 survey) */
#define GM20B_PTIMER_TIME_0 0x009400u     /* [HW] free running ns counter, low word; counts (survey) */
#define GM20B_PTIMER_TIME_1 0x009410u     /* [HW] high word */
#define GM20B_PTOP_INFO     0x022700u     /* [HW] 64 words describing the engines */
#define GM20B_PTOP_WORDS    64u

/* PRIV ring (see privring.c) */
#define GM20B_PRIV_137250   0x137250u     /* [HW] */
#define GM20B_PRIV_12004C   0x12004cu     /* [HW] */
#define GM20B_PRIV_122204   0x122204u     /* [HW] */
#define GM20B_PRIV_122354   0x122354u     /* [HW] clock timeout */
#define GM20B_PRIV_128328   0x128328u     /* [HW] clock timeout */
#define GM20B_PRIV_124320   0x124320u     /* [HW] clock timeout */
#define GM20B_PRIV_STATUS   0x120058u     /* [HW] read only, logged */
#define GM20B_PMC_ENABLE_PRIV (1u << 5)   /* [HW] toggled during ring init */

/* ---- Falcon v5 (offsets from the Falcon base, which is itself an offset from BAR0) ---- */
#define GM20B_FALCON_PMU    0x10a000u     /* [HW] 24 KiB IMEM / 24 KiB DMEM */
#define GM20B_FALCON_FECS   0x409000u     /* [HW] 24 KiB IMEM /  4 KiB DMEM */
#define GM20B_FALCON_GPCCS  0x41a000u     /* [HW] 14 KiB IMEM /  3 KiB DMEM (needs ring init first) */

#define FLCN_UC_CTRL        0x100u        /* bit1 start, bit4 stopped, bit6 start via UC_CTRL_A */
#define FLCN_ENTRY          0x104u
#define FLCN_CAPS           0x108u        /* bits 8:0 IMEM, bits 17:9 DMEM, 256-byte units */
#define FLCN_DMACTL         0x10cu        /* bits 2:1 = memory scrubbing */
#define FLCN_CAPS2          0x12cu        /* bits 3:0 = Falcon version */
#define FLCN_UC_CTRL_A      0x130u
#define FLCN_IMEMC          0x180u
#define FLCN_IMEMD          0x184u
#define FLCN_IMEMT          0x188u
#define FLCN_DMEMC          0x1c0u
#define FLCN_DMEMD          0x1c4u
#define FLCN_SCTL           0x240u        /* security status, logged only */

#define FLCN_UC_START       (1u << 1)
#define FLCN_UC_STOPPED     (1u << 4)
#define FLCN_UC_VIA_CTRL_A  (1u << 6)
#define FLCN_MEMC_WRITE_INC (1u << 24)    /* auto-increment write port */
#define FLCN_MEMC_READ_INC  (1u << 25)    /* auto-increment read port */
#define FLCN_PAGE_BYTES     256u

#endif

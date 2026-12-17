/* SPDX-License-Identifier: GPL-2.0-only
 * SPDX-FileCopyrightText: 2026 steck0714
 * SPDX-FileCopyrightText: 2018 naehrwert
 * SPDX-FileCopyrightText: 2019-2020 CTCaer (hekate, GPL-2.0-only)
 * Author: steck0714 (dumped the GM20B registers and recorded the logs on a real Erista console)
 * SPDX-FileCopyrightText: 2014-2019 NVIDIA CORPORATION; 2010 Google, Inc.; 2026 ruje0504-2 (sequence follows t210_power.c, see docs/PROVENANCE.md)
 * Tegra210 SoC / power-rail registers used by the GPU power sequence (Erista).
 * Same licence as power_erista.c: see ../docs/LICENSING.md.
 * [HW] = read or written on real hardware with a result (one Erista console). */
#ifndef GM20B_POWER_REGS_H
#define GM20B_POWER_REGS_H

/* ---- Tegra210 SoC side (absolute physical addresses) ---------------------------------- */
#define T210_HIDREV         0x70000804u   /* [HW] T210 if (v & 0xfff0) == 0x2110 */
#define T210_CLK_ENB_H      0x60006014u   /* [HW] bit15 = I2C5 clock */
#define T210_CLK_ENB_X      0x60006280u   /* [HW] */
#define T210_CLK_ENB_X_SET  0x60006284u   /* [HW] */
#define T210_CLK_ENB_X_CLR  0x60006288u   /* [HW] */
#define T210_RST_X          0x6000628cu   /* [HW] */
#define T210_RST_X_SET      0x60006290u   /* [HW] */
#define T210_RST_X_CLR      0x60006294u   /* [HW] */
#define T210_PLLP_OUT5      0x6000667cu   /* [HW] */
#define T210_GPU_RG_CNTRL   0x7000e6d4u   /* [HW] bit0 = clamp */

#define T210_GPU_CLK_BITS   ((1u << 24) | (1u << 29))  /* [HW] GPU clock gate, GPU reference clock */
#define T210_GPU_RST_BIT    (1u << 24)                 /* [HW] same bit number in CLK_ENB_X and RST_X */
#define T210_PLLP_OUT5_204M 0x02070000u                /* [HW] */
#define T210_PLLP_OUT5_MASK 0xff070000u                /* [HW] */

/* ---- Power rail (Erista) -------------------------------------------------------------- */
#define GM20B_I2C_RAIL      0x1c   /* [HW] MAX77621 (7bit address) */
#define GM20B_RAIL_VOUT     0x00   /* bit7 = enable, bits6:0 = 606.25 mV + 6.25 mV * code */
#define GM20B_RAIL_DVS      0x01   /* second voltage slot, same encoding */
#define GM20B_RAIL_CTRL1    0x02
#define GM20B_RAIL_CTRL2    0x03
#define GM20B_RAIL_ID1      0x04   /* reads 0x12 on the measured console */
#define GM20B_RAIL_ID_VAL   0x12
#define GM20B_RAIL_CTRL1_RUN 0xb0
#define GM20B_RAIL_CTRL2_RUN 0xc1
#define GM20B_RAIL_CODE_MIN 0x37   /* 0.95 V */
#define GM20B_RAIL_CODE_MAX 0x3f   /* 1.00 V */

#define GM20B_I2C_PMIC      0x3c   /* [HW] MAX77620 (7bit address) */
#define GM20B_PMIC_GPIO6    0x3c   /* rail enable pin */
#define GM20B_PMIC_AME      0x40
#define GM20B_GPIO_OUT_HIGH 0x09   /* push-pull, output, drive 1 */

#endif

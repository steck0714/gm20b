/* SPDX-License-Identifier: GPL-2.0-only
 * SPDX-FileCopyrightText: 2026 steck0714; portions derived from GPL-2.0 sources, see docs/PROVENANCE.md
 * SPDX-FileCopyrightText: 2018 naehrwert
 * SPDX-FileCopyrightText: 2018-2026 CTCaer (hekate, GPL-2.0-only)
 * Author: steck0714 (dumped the GM20B registers and recorded the logs on a real Erista console)
 * Tegra210 I2C5 master, normal (non packet) mode, 1 or 2 byte transfers. Shared by the UEFI / Linux / Windows front
 * ends. Logic taken from clean/gpuping/GpuPing.c (branch winx-test), which follows hekate bdk/soc/i2c.c. */
#ifndef TEGRA_I2C_H
#define TEGRA_I2C_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct t210_i2c {
    void *ctx;
    uint32_t (*read32)(void *ctx, uint32_t phys_addr);
    void     (*write32)(void *ctx, uint32_t phys_addr, uint32_t value);
    void     (*delay_us)(void *ctx, uint32_t us);
    void     (*lock)(void *ctx);      /* may be NULL; held for one whole transaction (UEFI: RaiseTPL(TPL_NOTIFY)) */
    void     (*unlock)(void *ctx);    /* may be NULL */
} t210_i2c;

void t210_i2c_init(t210_i2c *i, void *ctx,
                   uint32_t (*read32)(void *, uint32_t), void (*write32)(void *, uint32_t, uint32_t),
                   void (*delay_us)(void *, uint32_t),
                   void (*lock)(void *), void (*unlock)(void *));
/* 0 = ok, -1 = timeout or NACK/error status */
int t210_i2c_read(t210_i2c *i, uint8_t dev7, uint8_t reg, uint8_t *value);
int t210_i2c_write(t210_i2c *i, uint8_t dev7, uint8_t reg, uint8_t value);

#ifdef __cplusplus
}
#endif

#endif

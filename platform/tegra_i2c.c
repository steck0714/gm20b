/* SPDX-License-Identifier: GPL-2.0-only
 * SPDX-FileCopyrightText: 2026 steck0714; portions derived from GPL-2.0 sources, see docs/PROVENANCE.md
 * SPDX-FileCopyrightText: 2018 naehrwert
 * SPDX-FileCopyrightText: 2018-2026 CTCaer (hekate, GPL-2.0-only)
 * Author: steck0714 (dumped the GM20B registers and recorded the logs on a real Erista console)
 * See tegra_i2c.h. */
#include "tegra_i2c.h"

#define I2C5            0x7000d000u
#define I2C_CNFG        0x00
#define I2C_ADDR0       0x04
#define I2C_DATA1       0x0c
#define I2C_STATUS      0x1c
#define I2C_LOAD        0x8c
#define CNFG_LEN2       (1u << 1)
#define CNFG_READ       (1u << 6)
#define CNFG_SEND       (1u << 9)
#define CNFG_NEW_FSM    (1u << 11)
#define CNFG_DEBOUNCE   (2u << 12)
#define LOAD_MSTR       (1u << 0)
#define LOAD_ALL        ((1u << 5) | (1u << 2) | LOAD_MSTR)   /* as hekate bdk/soc/i2c.c writes it */
#define CNFG_BASE       (CNFG_NEW_FSM | CNFG_DEBOUNCE)

#define RD(a)    i->read32(i->ctx, I2C5 + (a))
#define WR(a, v) i->write32(i->ctx, I2C5 + (a), (v))

void t210_i2c_init(t210_i2c *i, void *ctx,
                   uint32_t (*read32)(void *, uint32_t), void (*write32)(void *, uint32_t, uint32_t),
                   void (*delay_us)(void *, uint32_t),
                   void (*lock)(void *), void (*unlock)(void *))
{
    i->ctx = ctx; i->read32 = read32; i->write32 = write32;
    i->delay_us = delay_us; i->lock = lock; i->unlock = unlock;
}

static int xfer(t210_i2c *i, uint32_t addr, uint32_t cnfg)
{
    uint32_t n;

    WR(I2C_ADDR0, addr);
    WR(I2C_CNFG, cnfg);
    WR(I2C_LOAD, LOAD_ALL);
    for (n = 0; n < 10000 && (RD(I2C_LOAD) & LOAD_MSTR); n++) i->delay_us(i->ctx, 1);
    if (n == 10000) return -1;
    WR(I2C_CNFG, cnfg | CNFG_SEND);
    i->delay_us(i->ctx, 20);
    for (n = 0; n < 10000 && (RD(I2C_STATUS) & 0x100); n++) i->delay_us(i->ctx, 1);
    return (n == 10000 || (RD(I2C_STATUS) & 0xf)) ? -1 : 0;
}

int t210_i2c_read(t210_i2c *i, uint8_t dev7, uint8_t reg, uint8_t *value)
{
    int r;

    if (i->lock) i->lock(i->ctx);
    WR(I2C_DATA1, reg);
    r = xfer(i, (uint32_t)dev7 << 1, CNFG_BASE);
    if (r == 0) r = xfer(i, ((uint32_t)dev7 << 1) | 1, CNFG_BASE | CNFG_READ);
    if (r == 0) *value = (uint8_t)RD(I2C_DATA1);
    if (i->unlock) i->unlock(i->ctx);
    return r;
}

int t210_i2c_write(t210_i2c *i, uint8_t dev7, uint8_t reg, uint8_t value)
{
    int r;

    if (i->lock) i->lock(i->ctx);
    WR(I2C_DATA1, (uint32_t)reg | ((uint32_t)value << 8));
    r = xfer(i, (uint32_t)dev7 << 1, CNFG_BASE | CNFG_LEN2);
    if (i->unlock) i->unlock(i->ctx);
    return r;
}

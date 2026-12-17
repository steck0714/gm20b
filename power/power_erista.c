/* SPDX-License-Identifier: GPL-2.0-only
 * SPDX-FileCopyrightText: 2026 steck0714
 * SPDX-FileCopyrightText: 2018 naehrwert
 * SPDX-FileCopyrightText: 2019-2020 CTCaer (hekate, GPL-2.0-only)
 * Author: steck0714 (dumped the GM20B registers and recorded the logs on a real Erista console)
 * SPDX-FileCopyrightText: 2014-2019 NVIDIA CORPORATION; 2010 Google, Inc.; 2026 ruje0504-2 (sequence follows t210_power.c, see docs/PROVENANCE.md)
 * GM20B power sequence for Erista (Tegra210 + MAX77621 rail + MAX77620 GPIO6).
 * Order and values follow what GpuPing (steck0714/W4T-Windows-Drivers, clean/gpuping, GPL-2.0-only) ran on a real
 * console, and GpuPing in turn follows t210_power.c (GPL-2.0-only; NVIDIA, Google, ruje0504-2), hekate
 * bdk/power/max7762x (GPL-2.0) and Switchroot nvgpu (GPL-2.0). Because the sequence is taken from those, this file is
 * GPL-2.0-only. See docs/LICENSING.md. Every step is logged BEFORE it is executed, so a hang points at the step. */
#include "gm20b_power.h"

#define SAY(s, v) do { if (io->log) io->log(io->ctx, (s), (v)); } while (0)
#define RD(a)     io->read32(io->ctx, (a))
#define WR(a, v)  io->write32(io->ctx, (a), (v))
#define US(n)     io->delay_us(io->ctx, (n))

/* Write, read back, compare. The PMIC GPIO register has a pin-level bit that is not ours: compare only 0x0b. */
static int i2c_set(const gm20b_io *io, uint8_t dev, uint8_t reg, uint8_t v)
{
    uint8_t back = (uint8_t)~v;
    if (io->i2c_write(io->ctx, dev, reg, v) || io->i2c_read(io->ctx, dev, reg, &back)) return -1;
    if (dev == GM20B_I2C_PMIC && reg == GM20B_PMIC_GPIO6) return ((back ^ v) & 0x0b) ? -1 : 0;
    return back == v ? 0 : -1;
}

/* After a write to a register that is supposed to change, wait a little and check the masked value. */
static int check(const gm20b_io *io, uint32_t addr, uint32_t mask, uint32_t want)
{
    US(2);
    return (RD(addr) & mask) == want ? 0 : -1;
}

static int rail_code_ok(uint8_t v)
{
    uint8_t code = v & 0x7f;
    return code >= GM20B_RAIL_CODE_MIN && code <= GM20B_RAIL_CODE_MAX;
}

gm20b_status gm20b_power_probe(const gm20b_io *io, gm20b_saved *s)
{
    uint8_t id, ame, vout, dvs, c1, c2, gpio;
    uint32_t v = RD(T210_HIDREV);

    s->stage = 0;
    SAY("HIDREV", v);
    if ((v & 0xfff0u) != 0x2110u) return GM20B_ERR_WRONG_SOC;
    if (!(RD(T210_RST_X) & T210_GPU_RST_BIT) || !(RD(T210_GPU_RG_CNTRL) & 1u)) return GM20B_ERR_NOT_IDLE;
    if (!(RD(T210_CLK_ENB_H) & (1u << 15))) return GM20B_ERR_CLOCK_OFF;

    if (io->i2c_read(io->ctx, GM20B_I2C_RAIL, GM20B_RAIL_ID1, &id) ||
        io->i2c_read(io->ctx, GM20B_I2C_RAIL, GM20B_RAIL_VOUT, &vout) ||
        io->i2c_read(io->ctx, GM20B_I2C_RAIL, GM20B_RAIL_DVS, &dvs) ||
        io->i2c_read(io->ctx, GM20B_I2C_RAIL, GM20B_RAIL_CTRL1, &c1) ||
        io->i2c_read(io->ctx, GM20B_I2C_RAIL, GM20B_RAIL_CTRL2, &c2) ||
        io->i2c_read(io->ctx, GM20B_I2C_PMIC, GM20B_PMIC_GPIO6, &gpio) ||
        io->i2c_read(io->ctx, GM20B_I2C_PMIC, GM20B_PMIC_AME, &ame))
        return GM20B_ERR_PMIC_MISMATCH;
    SAY("rail ID1", id);
    SAY("rail VOUT", vout);
    SAY("rail VOUT_DVS", dvs);
    SAY("rail CONTROL1", c1);
    SAY("rail CONTROL2", c2);
    SAY("GPIO6", gpio);
    SAY("AME_GPIO", ame);

    /* Continue only if: the rail is off, VOUT is 0.95..1.00 V, and its enable pin is a plain GPIO that is not
     * already driving high. DVS is not checked: it is set to the VOUT value before power-on and restored after. */
    if (id != GM20B_RAIL_ID_VAL || (vout & 0x80) || !rail_code_ok(vout) ||
        (ame & (1u << 6)) || (!(gpio & 0x02) && (gpio & 0x08)))
        return GM20B_ERR_PMIC_MISMATCH;

    s->vout = vout; s->dvs = dvs; s->ctrl1 = c1; s->ctrl2 = c2; s->gpio6 = gpio;
    s->clk_enb_x = RD(T210_CLK_ENB_X);
    s->pllp_out5 = RD(T210_PLLP_OUT5);
    SAY("saved CLK_ENB_X", s->clk_enb_x);
    SAY("saved PLLP_OUT5", s->pllp_out5);
    return GM20B_OK;
}

/* One pass over the whole restore. Returns non-zero if any step did not read back. */
static int restore_once(const gm20b_io *io, const gm20b_saved *s)
{
    int bad = 0;

    SAY("restore from stage", (uint32_t)s->stage);
    /* Clamp first, then reset, clocks, PLL, and the rail. Keep going after a failure: everything must be tried. */
    if (s->stage >= 6) {
        WR(T210_GPU_RG_CNTRL, 1);              bad |= check(io, T210_GPU_RG_CNTRL, 1, 1);                    US(10);
        WR(T210_RST_X_SET, T210_GPU_RST_BIT);  bad |= check(io, T210_RST_X, T210_GPU_RST_BIT, T210_GPU_RST_BIT); US(10);
    }
    if (s->stage >= 5) {
        uint32_t was = s->clk_enb_x & T210_GPU_CLK_BITS;
        if (T210_GPU_CLK_BITS & ~s->clk_enb_x) WR(T210_CLK_ENB_X_CLR, T210_GPU_CLK_BITS & ~s->clk_enb_x);
        if (was) WR(T210_CLK_ENB_X_SET, was);
        bad |= check(io, T210_CLK_ENB_X, T210_GPU_CLK_BITS, was);
    }
    if (s->stage >= 4) {
        uint32_t keep = s->pllp_out5 & T210_PLLP_OUT5_MASK;
        WR(T210_PLLP_OUT5, (RD(T210_PLLP_OUT5) & ~T210_PLLP_OUT5_MASK) | keep);
        bad |= check(io, T210_PLLP_OUT5, T210_PLLP_OUT5_MASK, keep);
    }
    if (s->stage >= 3) bad |= i2c_set(io, GM20B_I2C_PMIC, GM20B_PMIC_GPIO6, s->gpio6);   /* rail off before its settings */
    if (s->stage >= 2) {
        bad |= i2c_set(io, GM20B_I2C_RAIL, GM20B_RAIL_VOUT, s->vout);
        bad |= i2c_set(io, GM20B_I2C_RAIL, GM20B_RAIL_DVS, s->dvs);
    }
    if (s->stage >= 1) {
        bad |= i2c_set(io, GM20B_I2C_RAIL, GM20B_RAIL_CTRL1, s->ctrl1);
        bad |= i2c_set(io, GM20B_I2C_RAIL, GM20B_RAIL_CTRL2, s->ctrl2);
    }
    return bad;
}

gm20b_status gm20b_power_off(const gm20b_io *io, gm20b_saved *s)
{
    int tries;

    /* A single transient I2C error must not leave the GPU rail on, and the front ends exit after this: retry here. */
    for (tries = 0; tries < 3; tries++) {
        if (tries) { SAY("restore failed, trying again", (uint32_t)tries); US(1000); }
        if (!restore_once(io, s)) { s->stage = 0; return GM20B_OK; }
    }
    /* The stage is kept, so that calling gm20b_power_off() again retries once more. */
    return GM20B_ERR_RESTORE_FAILED;
}

/* Rolls back what has been done; a failed rollback wins over the original error. */
static gm20b_status fail(const gm20b_io *io, gm20b_saved *s, gm20b_status why)
{
    return gm20b_power_off(io, s) == GM20B_OK ? why : GM20B_ERR_RESTORE_FAILED;
}

gm20b_status gm20b_power_on(const gm20b_io *io, gm20b_saved *s, uint32_t *boot0)
{
    gm20b_status st;
    uint32_t v;

    *boot0 = 0;
    st = gm20b_power_probe(io, s);
    if (st != GM20B_OK) return st;

    SAY("step 1: rail CONTROL1/2", ((uint32_t)GM20B_RAIL_CTRL1_RUN << 8) | GM20B_RAIL_CTRL2_RUN);
    s->stage = 1;
    if (i2c_set(io, GM20B_I2C_RAIL, GM20B_RAIL_CTRL1, GM20B_RAIL_CTRL1_RUN) ||
        i2c_set(io, GM20B_I2C_RAIL, GM20B_RAIL_CTRL2, GM20B_RAIL_CTRL2_RUN))
        return fail(io, s, GM20B_ERR_WRITE_FAILED);

    SAY("step 2: both voltage slots, enable bit", s->vout | 0x80u);
    s->stage = 2;
    if (i2c_set(io, GM20B_I2C_RAIL, GM20B_RAIL_DVS, (uint8_t)(s->vout | 0x80)) ||
        i2c_set(io, GM20B_I2C_RAIL, GM20B_RAIL_VOUT, (uint8_t)(s->vout | 0x80)))
        return fail(io, s, GM20B_ERR_WRITE_FAILED);

    SAY("step 3: GPIO6 high", GM20B_GPIO_OUT_HIGH);
    s->stage = 3;
    if (i2c_set(io, GM20B_I2C_PMIC, GM20B_PMIC_GPIO6, GM20B_GPIO_OUT_HIGH)) return fail(io, s, GM20B_ERR_WRITE_FAILED);
    US(5000);

    v = (s->pllp_out5 & ~T210_PLLP_OUT5_MASK) | T210_PLLP_OUT5_204M;
    SAY("step 4: PLLP_OUT5 204 MHz", v);
    s->stage = 4;
    WR(T210_PLLP_OUT5, v);
    if (check(io, T210_PLLP_OUT5, T210_PLLP_OUT5_MASK, T210_PLLP_OUT5_204M)) return fail(io, s, GM20B_ERR_WRITE_FAILED);

    SAY("step 5: GPU clocks on", T210_GPU_CLK_BITS);
    s->stage = 5;
    WR(T210_CLK_ENB_X_SET, T210_GPU_CLK_BITS);
    if (check(io, T210_CLK_ENB_X, T210_GPU_CLK_BITS, T210_GPU_CLK_BITS)) return fail(io, s, GM20B_ERR_WRITE_FAILED);
    US(10);

    SAY("step 6: hold reset, remove clamp", 0);
    s->stage = 6;
    WR(T210_RST_X_SET, T210_GPU_RST_BIT);
    US(10);
    WR(T210_GPU_RG_CNTRL, 0);
    if (check(io, T210_GPU_RG_CNTRL, 1, 0)) return fail(io, s, GM20B_ERR_WRITE_FAILED);
    US(10);

    SAY("step 7: release reset with the gate clock stopped", T210_GPU_RST_BIT);
    s->stage = 7;
    WR(T210_CLK_ENB_X_CLR, T210_GPU_RST_BIT);   /* same bit number in the clock and reset registers */
    US(2);
    WR(T210_RST_X_CLR, T210_GPU_RST_BIT);
    US(2);
    WR(T210_CLK_ENB_X_SET, T210_GPU_RST_BIT);
    if (check(io, T210_RST_X, T210_GPU_RST_BIT, 0) ||
        check(io, T210_CLK_ENB_X, T210_GPU_CLK_BITS, T210_GPU_CLK_BITS))
        return fail(io, s, GM20B_ERR_WRITE_FAILED);
    US(100);

    SAY("step 8: read BOOT_0 (a hang here means the GPU did not answer)", GM20B_BAR0 + GM20B_BOOT_0);
    *boot0 = RD(GM20B_BAR0 + GM20B_BOOT_0);
    SAY("BOOT_0", *boot0);
    if (*boot0 == 0 || *boot0 == 0xffffffffu) return fail(io, s, GM20B_ERR_NO_ANSWER);
    return GM20B_OK;
}

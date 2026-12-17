/* SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 steck0714
 * Author: steck0714 (dumped the GM20B registers and recorded the logs on a real Erista console) */
#include "gm20b.h"

uint32_t gm20b_rd(const gm20b_io *io, uint32_t off)
{
    return io->read32(io->ctx, GM20B_BAR0 + off);
}

void gm20b_wr(const gm20b_io *io, uint32_t off, uint32_t value)
{
    io->write32(io->ctx, GM20B_BAR0 + off, value);
}

uint32_t gm20b_engine_enable(const gm20b_io *io, uint32_t mask)
{
    uint32_t before = gm20b_rd(io, GM20B_PMC_ENABLE);
    if (io->log) io->log(io->ctx, "engine enable", before | mask);
    gm20b_wr(io, GM20B_PMC_ENABLE, before | mask);
    return before;
}

void gm20b_engine_restore(const gm20b_io *io, uint32_t saved)
{
    gm20b_wr(io, GM20B_PMC_ENABLE, saved);
    if (io->log) io->log(io->ctx, "PMC_ENABLE restored", gm20b_rd(io, GM20B_PMC_ENABLE));
}

unsigned gm20b_read_ptop(const gm20b_io *io, uint32_t out[GM20B_PTOP_WORDS])
{
    unsigned i, n = 0;
    for (i = 0; i < GM20B_PTOP_WORDS; i++) {
        out[i] = gm20b_rd(io, GM20B_PTOP_INFO + i * 4);
        if (out[i]) n++;
    }
    return n;
}

static const char *const status_names[] = {
    "OK", "WRONG_SOC", "GPU_NOT_IDLE", "I2C5_CLOCK_OFF", "PMIC_MISMATCH", "WRITE_FAILED", "NO_ANSWER",
    "RESTORE_FAILED (power off now)", "FALCON_NOT_READY", "FALCON_DID_NOT_RUN", "BAD_ARG"
};
/* compile-time check: one name per gm20b_status value (fails to compile if the enum grows and this table does not) */
typedef char status_names_match_enum[(sizeof(status_names) / sizeof(status_names[0]) == (size_t)GM20B_ERR_BAD_ARG + 1u) ? 1 : -1];

const char *gm20b_status_name(gm20b_status s)
{
    return (unsigned)s < sizeof(status_names) / sizeof(status_names[0]) ? status_names[s] : "?";
}

/* SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 steck0714
 * Author: steck0714 (dumped the GM20B registers and recorded the logs on a real Erista console)
 * Ping program for a Falcon v5 (source: asm/falcon_ping.asm, assembled with envytools `envyas -m falcon -V fuc5`).
 * D[4] = D[0] + 0x57344321, then exit. Our own code, no vendor firmware. */
#include "gm20b.h"

static const uint8_t ping_code[] = {
    0x01, 0x00, 0x98, 0x12, 0x00, 0x43, 0x21, 0x43, 0xf1, 0x33,
    0x34, 0x57, 0xbc, 0x23, 0x20, 0xb5, 0x12, 0x01, 0xf8, 0x02
};

gm20b_status gm20b_falcon_selftest(const gm20b_io *io, uint32_t base, uint32_t engine_mask)
{
    uint32_t din[2] = { GM20B_PING_IN, 0 }, out[2] = { 0, 0 };
    uint32_t saved = gm20b_engine_enable(io, engine_mask);
    gm20b_status st;

    if ((gm20b_rd(io, GM20B_PMC_ENABLE) & engine_mask) != engine_mask) st = GM20B_ERR_WRITE_FAILED;
    else st = gm20b_falcon_exec(io, base, ping_code, sizeof(ping_code), din, 2, out, 2, 10000);

    if (st == GM20B_OK) {
        if (io->log) { io->log(io->ctx, "ping D[0]", out[0]); io->log(io->ctx, "ping D[4]", out[1]); }
        if (out[0] != GM20B_PING_IN || out[1] != GM20B_PING_IN + GM20B_PING_ADD) st = GM20B_ERR_FALCON_NO_RUN;
    }
    gm20b_engine_restore(io, saved);
    return st;
}

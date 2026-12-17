/* SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 steck0714
 * Author: steck0714 (dumped the GM20B registers and recorded the logs on a real Erista console)
 * Register dump helper. No printf: the caller's log() gets a fixed "reg XXXXXXXX" label and the value. */
#include "gm20b.h"

void gm20b_dump_block(const gm20b_io *io, const char *name, uint32_t base, uint32_t len, int falcon)
{
    static const char hex[] = "0123456789abcdef";
    char line[] = "reg 00000000";
    uint32_t off, v, a, i, errors = 0;

    for (off = 0; off < len; off += 4) {
        a = GM20B_BAR0 + base + off;
        if ((off & 0xffu) == 0 && io->log) io->log(io->ctx, name, a);   /* printed first: a hang is within this 256 bytes */
        if (falcon && (off == 0x64u || (off >= 0x180u && off < 0x200u))) continue;
        v = io->read32(io->ctx, a);
        /* 0xbadfxxxx: unit off or unreachable. 0xbad0xxxx: no such register (PMC reads 0xbad00200 on the console). */
        if ((v >> 16) == 0xbadfu || (v >> 16) == 0xbad0u) { if (!errors++ && io->log) io->log(io->ctx, "first error value", v); continue; }
        if (!v) continue;
        for (i = 0; i < 8; i++) line[4 + i] = hex[(a >> (28 - 4 * i)) & 0xfu];
        if (io->log) io->log(io->ctx, line, v);
    }
    if (io->log) io->log(io->ctx, "error reads in block", errors);
}

/* SPDX-License-Identifier: GPL-2.0-only
 * SPDX-FileCopyrightText: 2026 steck0714; portions derived from GPL-2.0 sources, see docs/PROVENANCE.md
 * Author: steck0714 (dumped the GM20B registers and recorded the logs on a real Erista console)
 * Run tools/falcon_mmio.asm (fuc5) on FECS or GPCCS and report what the Falcon's MMIO window returned.
 * Layout in DMEM (words): [0]=entries, [1]=finished, [2]=own CAPS read through I[], [3]=unused,
 * then per entry 4 words { cmd, value to write, value read, last MMIO_CTRL }. */
#include "gm20b_tool.h"

#define LOG(s, v) do { if (io->log) io->log(io->ctx, (s), (v)); } while (0)

/* falcon_mmio.asm, assembled with: envyas -m falcon -V fuc5 */
static const uint8_t mmio_code[] = {
    0x00, 0x00, 0x49, 0x00, 0x42, 0xcf, 0x98, 0x00, 0xb5, 0x08, 0x02, 0x98,
    0x01, 0x00, 0x02, 0x10, 0x98, 0x23, 0x00, 0x98, 0x24, 0x01, 0x85, 0x00,
    0xcc, 0x00, 0xf0, 0x53, 0x01, 0xf6, 0x54, 0x00, 0xf0, 0x39, 0x1f, 0x85,
    0x00, 0xca, 0x00, 0xf0, 0x53, 0x01, 0xf6, 0x53, 0x00, 0x46, 0x00, 0x40,
    0xcf, 0x57, 0x00, 0xc8, 0x78, 0x1f, 0xf4, 0x0b, 0x09, 0xb6, 0x62, 0x01,
    0xf4, 0x1b, 0xf4, 0x46, 0x00, 0x01, 0xb6, 0x62, 0x01, 0xf4, 0x1b, 0xfd,
    0x89, 0x00, 0xcb, 0x00, 0xf0, 0x93, 0x01, 0xcf, 0x98, 0x00, 0xb5, 0x28,
    0x02, 0xb5, 0x27, 0x03, 0xb6, 0x20, 0x10, 0x98, 0x09, 0x01, 0xb6, 0x90,
    0x01, 0xb5, 0x09, 0x01, 0xb6, 0x12, 0x01, 0xf4, 0x1b, 0xa9, 0xf8, 0x02
};

gm20b_status gm20b_falcon_mmio(const gm20b_io *io, uint32_t base, const gm20b_mmio_op *ops, uint32_t n)
{
    uint32_t din[4 + 4 * GM20B_MMIO_MAX_OPS], dout[4 + 4 * GM20B_MMIO_MAX_OPS];
    uint32_t words, k, saved;
    gm20b_falcon_info info;
    gm20b_status st;

    if (!ops || n == 0 || n > GM20B_MMIO_MAX_OPS) return GM20B_ERR_BAD_ARG;
    words = 4u + 4u * n;

    LOG("mmio: falcon", base);
    info.caps = info.caps2 = 0;     /* probe may return before filling these */
    saved = gm20b_engine_enable(io, GM20B_PMC_ENABLE_GR);
    st = gm20b_falcon_probe(io, base, &info);
    if (st != GM20B_OK) { LOG("mmio: not a ready v5/v6, not loading", info.caps2); goto out; }

    for (k = 0; k < n; k++)
        LOG("mmio: host read before", gm20b_rd(io, ops[k].cmd & ~GM20B_MMIO_WRITE));

    for (k = 0; k < words; k++) din[k] = 0;
    din[0] = n;
    for (k = 0; k < n; k++) { din[4 + 4 * k] = ops[k].cmd; din[5 + 4 * k] = ops[k].value; }

    LOG("mmio: start", n);
    st = gm20b_falcon_exec(io, base, mmio_code, sizeof mmio_code, din, words, dout, words, 200000);
    if (st != GM20B_OK) goto out;

    LOG("mmio: entries finished", dout[1]);
    LOG("mmio: CAPS read by the program", dout[2]);
    LOG("mmio: CAPS read by the host", info.caps);
    {
    uint32_t pending = 0;
    for (k = 0; k < n; k++) {
        uint32_t cmd = dout[4 + 4 * k], val = dout[5 + 4 * k], got = dout[6 + 4 * k], ctrl = dout[7 + 4 * k];

        LOG((cmd & GM20B_MMIO_WRITE) ? "mmio WRITE register" : "mmio read register", cmd & ~GM20B_MMIO_WRITE);
        if (cmd & GM20B_MMIO_WRITE) LOG("   value written", val);
        else LOG("   falcon got", got);
        /* seen on the console: PTIMER, PMC and BOOT_0 read 0xBADF1100 from inside the Falcon although the host reads them fine */
        if (!(cmd & GM20B_MMIO_WRITE) && (got >> 16) == 0xbadfu) LOG("   (error value: not reachable from this Falcon)", got);
        LOG("   MMIO_CTRL after", ctrl);
        /* the program counts an entry as finished even when its wait loop ran out: bit31 is then still set */
        if (ctrl & 0x80000000u) { LOG("   TIMED OUT (still pending)", cmd & ~GM20B_MMIO_WRITE); pending++; }
        LOG("   host now reads", gm20b_rd(io, cmd & ~GM20B_MMIO_WRITE));
    }
    if (dout[1] != n || dout[2] != info.caps || pending) st = GM20B_ERR_FALCON_NO_RUN;
    }
out:
    gm20b_engine_restore(io, saved);
    return st;
}

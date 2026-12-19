/* SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 steck0714
 * SPDX-FileCopyrightText: 2016 NVIDIA CORPORATION (load / start order of nouveau falcon v1, MIT; see THIRD-PARTY.txt)
 * Author: steck0714 (dumped the GM20B registers and recorded the logs on a real Erista console)
 * Falcon v5/v6 control: probe, load our own code, start, wait, read results.
 * The load / start order (IMEM auto-increment with a new tag every 256 bytes, DMEM auto-increment, start through
 * 0x130 when UC_CTRL bit 6 is set) is the one of nvkm_falcon_v1_load_imem / load_dmem / start in Linux nouveau
 * (drivers/gpu/drm/nouveau/nvkm/falcon/v1.c, MIT, Copyright (c) 2016 NVIDIA CORPORATION), re-expressed here.
 * The notice is kept in THIRD-PARTY.txt. Verified on an Erista for PMU, FECS and (after ring init) GPCCS
 * with a 20-byte program in one 256-byte page. */
/* Copyright (c) 2016, NVIDIA CORPORATION. All rights reserved.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation files (the "Software"),
 * to deal in the Software without restriction, including without limitation
 * the rights to use, copy, modify, merge, publish, distribute, sublicense,
 * and/or sell copies of the Software, and to permit persons to whom the
 * Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL
 * THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
 * DEALINGS IN THE SOFTWARE.
 */
#include "gm20b.h"

#define LOG(s, v) do { if (io->log) io->log(io->ctx, (s), (v)); } while (0)
#define F(off)    gm20b_rd(io, base + (off))
#define FW(off, v) gm20b_wr(io, base + (off), (v))

uint32_t gm20b_falcon_imem_bytes(uint32_t caps) { return (caps & 0x1ffu) * FLCN_PAGE_BYTES; }
uint32_t gm20b_falcon_dmem_bytes(uint32_t caps) { return ((caps >> 9) & 0x1ffu) * FLCN_PAGE_BYTES; }

gm20b_status gm20b_falcon_probe(const gm20b_io *io, uint32_t base, gm20b_falcon_info *info)
{
    uint32_t i, v;

    /* memory scrubbing must have finished (DMACTL bits 2:1 clear) */
    for (i = 0; i < 1000 && (F(FLCN_DMACTL) & 6u); i++) io->delay_us(io->ctx, 10);
    if (i == 1000) return GM20B_ERR_FALCON_NOT_READY;

    info->caps  = F(FLCN_CAPS);
    info->caps2 = v = F(FLCN_CAPS2);
    info->sctl  = F(FLCN_SCTL);
    info->version = v & 0xfu;
    info->imem_bytes = gm20b_falcon_imem_bytes(info->caps);
    info->dmem_bytes = gm20b_falcon_dmem_bytes(info->caps);
    LOG("falcon base", base);
    LOG("falcon CAPS", info->caps);
    LOG("falcon CAPS2", v);
    LOG("falcon SCTL", info->sctl);

    /* 0xBADFxxxx = the unit is off or unreachable (e.g. GPCCS before ring init) */
    if ((v >> 16) == 0xbadfu || info->version < 5u || info->version > 6u) return GM20B_ERR_FALCON_NOT_READY;
    return GM20B_OK;
}

static uint32_t pack_le32(const uint8_t *p, uint32_t len, uint32_t at)
{
    uint32_t w = 0, k;
    for (k = 0; k < 4; k++)
        if (at + k < len) w |= (uint32_t)p[at + k] << (8 * k);
    return w;
}

gm20b_status gm20b_falcon_exec(const gm20b_io *io, uint32_t base,
                               const uint8_t *code, uint32_t code_len,
                               const uint32_t *din, uint32_t din_words,
                               uint32_t *dout, uint32_t dout_words, uint32_t timeout_us)
{
    gm20b_falcon_info info;
    gm20b_status st = gm20b_falcon_probe(io, base, &info);
    uint32_t i, pages, tries;

    if (st != GM20B_OK) return st;
    if (!code || !code_len || code_len > info.imem_bytes) return GM20B_ERR_BAD_ARG;
    if ((din_words > 0 && !din) || (dout_words > 0 && !dout)) return GM20B_ERR_BAD_ARG;
    if (din_words > info.dmem_bytes / 4u || dout_words > info.dmem_bytes / 4u) return GM20B_ERR_BAD_ARG;   /* no overflow */

    /* IMEM: whole 256-byte pages, auto-increment from address 0; the tag is the page number */
    pages = (code_len + FLCN_PAGE_BYTES - 1) / FLCN_PAGE_BYTES;
    LOG("falcon: load code bytes", code_len);
    FW(FLCN_IMEMC, FLCN_MEMC_WRITE_INC);
    for (i = 0; i < pages * (FLCN_PAGE_BYTES / 4); i++) {
        if (i % (FLCN_PAGE_BYTES / 4) == 0) FW(FLCN_IMEMT, i / (FLCN_PAGE_BYTES / 4));
        FW(FLCN_IMEMD, pack_le32(code, code_len, i * 4));
    }

    FW(FLCN_DMEMC, FLCN_MEMC_WRITE_INC);
    for (i = 0; i < din_words; i++) FW(FLCN_DMEMD, din[i]);
    FW(FLCN_DMACTL, 0);
    FW(FLCN_ENTRY, 0);

    LOG("falcon: start", base);
    if (F(FLCN_UC_CTRL) & FLCN_UC_VIA_CTRL_A) FW(FLCN_UC_CTRL_A, FLCN_UC_START);
    else FW(FLCN_UC_CTRL, FLCN_UC_START);

    /* On the console UC_CTRL already read STOPPED before the first start, so right after the start request the bit can
     * still be the old one. Give it a short, bounded time to clear before waiting for it to be set again (a program that
     * finishes first, like the 20-byte ping, still leaves it set and just costs this delay). Not verified on hardware
     * for programs that run long (the mmio mode); the verified ping path is unchanged apart from the delay. */
    for (tries = 0; tries < 10 && (F(FLCN_UC_CTRL) & FLCN_UC_STOPPED); tries++) io->delay_us(io->ctx, 10);
    for (tries = 0; tries * 10u < timeout_us && !(F(FLCN_UC_CTRL) & FLCN_UC_STOPPED); tries++)
        io->delay_us(io->ctx, 10);
    LOG("falcon: UC_CTRL after", F(FLCN_UC_CTRL));
    if (!(F(FLCN_UC_CTRL) & FLCN_UC_STOPPED)) return GM20B_ERR_FALCON_NO_RUN;

    FW(FLCN_DMEMC, FLCN_MEMC_READ_INC);
    for (i = 0; i < dout_words; i++) dout[i] = F(FLCN_DMEMD);
    return GM20B_OK;
}

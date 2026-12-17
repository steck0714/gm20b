/* SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 steck0714
 * SPDX-FileCopyrightText: 2014 NVIDIA CORPORATION (sequence of nouveau gk20a privring, MIT; see THIRD-PARTY.txt)
 * Author: steck0714 (dumped the GM20B registers and recorded the logs on a real Erista console)
 * PRIV ring initialisation. The register sequence is the one of gk20a_privring_init_privring_ring() in Linux nouveau
 * (drivers/gpu/drm/nouveau/nvkm/subdev/privring/gk20a.c, MIT, Copyright (c) 2014 NVIDIA CORPORATION), re-expressed
 * for gm20b_io. The NVIDIA notice is kept in THIRD-PARTY.txt. Verified on an Erista: after this, GPCCS answers. */
/* Copyright (c) 2014, NVIDIA CORPORATION. All rights reserved.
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

static void wr(const gm20b_io *io, const char *what, uint32_t off, uint32_t v)
{
    LOG(what, v);
    gm20b_wr(io, off, v);
}

void gm20b_privring_init(const gm20b_io *io)
{
    wr(io, "ring: 0x137250 clear low 6 bits", GM20B_PRIV_137250, gm20b_rd(io, GM20B_PRIV_137250) & ~0x3fu);

    /* pulse the ring unit's enable bit in PMC_ENABLE */
    wr(io, "ring: PMC_ENABLE ring off", GM20B_PMC_ENABLE, gm20b_rd(io, GM20B_PMC_ENABLE) & ~GM20B_PMC_ENABLE_PRIV);
    io->delay_us(io->ctx, 20);
    wr(io, "ring: PMC_ENABLE ring on", GM20B_PMC_ENABLE, gm20b_rd(io, GM20B_PMC_ENABLE) | GM20B_PMC_ENABLE_PRIV);

    wr(io, "ring: 0x12004c", GM20B_PRIV_12004C, 0x4);
    wr(io, "ring: 0x122204", GM20B_PRIV_122204, 0x2);
    (void)gm20b_rd(io, GM20B_PRIV_122204);

    /* longer clock timeout */
    wr(io, "ring: 0x122354", GM20B_PRIV_122354, 0x800);
    wr(io, "ring: 0x128328", GM20B_PRIV_128328, 0x800);
    wr(io, "ring: 0x124320", GM20B_PRIV_124320, 0x800);

    io->delay_us(io->ctx, 100);
    LOG("ring: status 0x120058", gm20b_rd(io, GM20B_PRIV_STATUS));
}

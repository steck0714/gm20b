/* SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 steck0714
 * Author: steck0714 (dumped the GM20B registers and recorded the logs on a real Erista console)
 * GM20B (Tegra210 / Tegra X1 GPU) bring-up library for the ERISTA Nintendo Switch (not Mariko).
 * Scope: BOOT_0, engine inventory, PRIV ring init, running our own code on a Falcon.
 * (Power-on / power-off is the separate, GPL-2.0-only module in power/.)
 * Not in scope (not verified on hardware): 3D, context switching, ACR / signed firmware, display.
 * No firmware blobs. No OS or UEFI dependency: the caller supplies register, I2C, delay and log functions. */
#ifndef GM20B_H
#define GM20B_H

#include <stddef.h>
#include <stdint.h>
#include "gm20b_regs.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct gm20b_io {
    void *ctx;
    uint32_t (*read32)(void *ctx, uint32_t phys_addr);
    void     (*write32)(void *ctx, uint32_t phys_addr, uint32_t value);
    int      (*i2c_read)(void *ctx, uint8_t dev7, uint8_t reg, uint8_t *value);   /* 0 = ok */
    int      (*i2c_write)(void *ctx, uint8_t dev7, uint8_t reg, uint8_t value);   /* 0 = ok */
    void     (*delay_us)(void *ctx, uint32_t us);
    void     (*log)(void *ctx, const char *msg, uint32_t value);   /* called BEFORE each risky step; may be NULL */
} gm20b_io;

typedef enum {
    GM20B_OK = 0,
    GM20B_ERR_WRONG_SOC,        /* not a Tegra210 */
    GM20B_ERR_NOT_IDLE,         /* GPU is not in reset + clamped: somebody else owns it */
    GM20B_ERR_CLOCK_OFF,        /* I2C5 controller clock is off */
    GM20B_ERR_PMIC_MISMATCH,    /* regulator does not look like what was measured on the console */
    GM20B_ERR_WRITE_FAILED,     /* a write did not read back */
    GM20B_ERR_NO_ANSWER,        /* BOOT_0 read back as all zeros / all ones */
    GM20B_ERR_RESTORE_FAILED,   /* power state could not be put back: power the console off */
    GM20B_ERR_FALCON_NOT_READY, /* Falcon unreachable (0xBADFxxxx), not v5/v6, or scrubbing did not finish */
    GM20B_ERR_FALCON_NO_RUN,    /* our program did not stop in time or left the wrong answer */
    GM20B_ERR_BAD_ARG           /* program or data does not fit in the Falcon memories */
} gm20b_status;

typedef struct gm20b_falcon_info {
    uint32_t caps, caps2, sctl;
    uint32_t imem_bytes, dmem_bytes;
    unsigned version;           /* CAPS2 bits 3:0 */
} gm20b_falcon_info;

const char *gm20b_status_name(gm20b_status s);

/* Power is NOT part of this MIT-licensed core. The Erista power sequence lives in power/ (GPL-2.0-only,
 * see power/gm20b_power.h and docs/LICENSING.md). Anyone may instead supply their own way of powering the GPU:
 * everything below only needs the GPU to be powered and BOOT_0 to read back as a GM20B. */
static inline int gm20b_boot0_is_gm20b(uint32_t boot0) { return (boot0 >> 20) == GM20B_BOOT_0_ID; }

/* gpu.c -------------------------------------------------------------------------------- */
uint32_t gm20b_rd(const gm20b_io *io, uint32_t off);                 /* BAR0 + off */
void     gm20b_wr(const gm20b_io *io, uint32_t off, uint32_t value);
/* Sets engine bits in PMC_ENABLE and returns the value to hand back to gm20b_engine_restore(). */
uint32_t gm20b_engine_enable(const gm20b_io *io, uint32_t mask);
void     gm20b_engine_restore(const gm20b_io *io, uint32_t saved_pmc_enable);
/* Reads PTOP_INFO (64 words) into out[]; returns the number of non-zero words. */
unsigned gm20b_read_ptop(const gm20b_io *io, uint32_t out[GM20B_PTOP_WORDS]);

/* dump.c ------------------------------------------------------------------------------- */
/* Logs every register in [base, base+len) (offsets from BAR0) that is neither zero nor a 0xbadfxxxx / 0xbad0xxxx error, one
 * "reg <address>" line each. The name line is logged first at every 256 bytes, so that a hang is localised.
 * falcon != 0: the Falcon code/data ports (+0x180..+0x1ff) and +0x64 are skipped, so no program memory is read out. */
void gm20b_dump_block(const gm20b_io *io, const char *name, uint32_t base, uint32_t len, int falcon);

/* privring.c --------------------------------------------------------------------------- */
/* Needed before GPCCS is reachable. Sequence as nouveau's gk20a privring init (see THIRD-PARTY.txt). */
void gm20b_privring_init(const gm20b_io *io);

/* falcon.c ----------------------------------------------------------------------------- */
uint32_t gm20b_falcon_imem_bytes(uint32_t caps);
uint32_t gm20b_falcon_dmem_bytes(uint32_t caps);
/* Engine must already be enabled in PMC_ENABLE. */
gm20b_status gm20b_falcon_probe(const gm20b_io *io, uint32_t base, gm20b_falcon_info *info);
/* Loads code at IMEM 0 and din[] at DMEM 0, starts at entry 0, waits for stop, reads dout[] from DMEM 0.
 * Only a single 256-byte code page has been verified on hardware.
 * GM20B_OK means "UC_CTRL reads stopped", which is NOT proof that the program ran: on the console UC_CTRL already
 * read 0x10 (stopped) before the first start. Check a value that only the program can have written, as
 * gm20b_falcon_selftest() and gm20b_falcon_mmio() do. */
gm20b_status gm20b_falcon_exec(const gm20b_io *io, uint32_t base,
                               const uint8_t *code, uint32_t code_len,
                               const uint32_t *din, uint32_t din_words,
                               uint32_t *dout, uint32_t dout_words, uint32_t timeout_us);

/* selftest.c: enable the engine, run the 20-byte ping program, check D[4] == D[0] + 0x57344321, restore. */
#define GM20B_PING_IN  0x11112222u
#define GM20B_PING_ADD 0x57344321u
gm20b_status gm20b_falcon_selftest(const gm20b_io *io, uint32_t base, uint32_t engine_mask);

#ifdef __cplusplus
}
#endif

#endif

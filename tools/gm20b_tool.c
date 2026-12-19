/* SPDX-License-Identifier: GPL-2.0-only
 * SPDX-FileCopyrightText: 2026 steck0714
 * Author: steck0714 (dumped the GM20B registers and recorded the logs on a real Erista console)
 * See gm20b_tool.h. Flow and results follow GpuPing 0.8 (Erista): see docs/STATUS.md. */
#include "gm20b_tool.h"
#include "gm20b_power.h"

#define SAY(s, v) do { if (io->log) io->log(io->ctx, (s), (v)); } while (0)

static const char *const names[] = { "dry", "go", "info", "falcon", "dump", "fecs", "ring", "mmio", "survey" };

/* Register offsets from BAR0 that each Falcon is asked to reach (same lists as GpuPing 0.9, which ran on the console: 13 and 6 entries).
 * The only writes go to CC_SCRATCH registers, which exist to hold scratch values. */
static const gm20b_mmio_op fecs_ops[] = {
    { 0x000000, 0 },                                                    /* BOOT_0, outside graphics */
    { 0x409604, 0 },                                                    /* cluster counts */
    { 0x409800 | GM20B_MMIO_WRITE, 0x57344321 }, { 0x409800, 0 },       /* FECS scratch */
    { 0x400700, 0 },                                                    /* graphics status */
    { 0x502608, 0 },                                                    /* cluster 0 core count */
    { 0x502800 | GM20B_MMIO_WRITE, 0x13572468 }, { 0x502800, 0 },       /* cluster 0 GPCCS scratch */
    { 0x009400, 0 }, { 0x009410, 0 },                                   /* PTIMER: outside graphics */
    { 0x000200, 0 },                                                    /* PMC_ENABLE seen from inside */
    { 0x400100, 0 }, { 0x400500, 0 },                                   /* PGRAPH interrupt / FIFO control, read only */
};
static const gm20b_mmio_op gpccs_ops[] = {
    { 0x000000, 0 },
    { 0x41a800 | GM20B_MMIO_WRITE, 0x24681357 }, { 0x41a800, 0 },       /* GPCCS scratch, address as nouveau uses it */
    { 0x502800, 0 }, { 0x502608, 0 },
    { 0x009400, 0 },                                                    /* PTIMER from the per-cluster Falcon */
};
#define COUNT(a) ((uint32_t)(sizeof(a) / sizeof((a)[0])))

/* No <string.h>: this file is also built for UEFI and other freestanding targets. */
static int same(const char *a, const char *b)
{
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

int gm20b_mode_from_name(const char *name)
{
    unsigned i;
    if (!name) return -1;
    for (i = 0; i < sizeof(names) / sizeof(names[0]); i++)
        if (same(name, names[i])) return (int)i;
    return -1;
}

const char *gm20b_mode_name(int mode)
{
    return (mode >= 0 && (unsigned)mode < sizeof(names) / sizeof(names[0])) ? names[mode] : "?";
}

static void inventory(const gm20b_io *io)
{
    uint32_t ptop[GM20B_PTOP_WORDS], i;

    SAY("inventory: reading GPU registers", GM20B_BAR0);
    SAY("PMC_ENABLE", gm20b_rd(io, GM20B_PMC_ENABLE));
    gm20b_read_ptop(io, ptop);
    for (i = 0; i < GM20B_PTOP_WORDS; i++)
        if (ptop[i]) { SAY("PTOP index", i); SAY("PTOP value", ptop[i]); }
}

static void dump_all(const gm20b_io *io)
{
    uint32_t saved;

    /* last argument 1 on purpose: GpuPing skipped +0x64 and +0x180..0x1ff in every block, PMC included, and that is
     * the read pattern that ran on the console. Reading those PMC offsets has not been tried. */
    gm20b_dump_block(io, "dump PMC", 0, 0x400, 1);
    saved = gm20b_engine_enable(io, GM20B_PMC_ENABLE_PMU);
    io->delay_us(io->ctx, 100);
    gm20b_dump_block(io, "dump PMU falcon", GM20B_FALCON_PMU, 0x1000, 1);
    gm20b_engine_restore(io, saved);
    /* Graphics Falcons are not enabled here; last, so that a hang loses nothing above. */
    gm20b_dump_block(io, "dump FECS falcon", GM20B_FALCON_FECS, 0x400, 1);
    gm20b_dump_block(io, "dump GPCCS falcon", GM20B_FALCON_GPCCS, 0x400, 1);
}

/* What survey() scans: { name, offset from BAR0, length, PMC_ENABLE bits to set }. All reads. Blocks whose enable bit is
 * not confirmed stay at the END: a hang loses everything after it, and the log shows which block it was. This is the table
 * of GpuPing 0.9 (it ran on the console without a hang). */
typedef struct { const char *name; uint32_t base, len, enable; } survey_block;
static const survey_block survey_blocks[] = {
    { "scan PRI ring",                0x120000, 0x100, 0 },
    { "scan PRI ring (gpc/fbp)",      0x122000, 0x100, 0 },
    { "scan PBUS",                    0x001000, 0x400, 0 },
    { "scan PFB / MC",                0x100000, 0x400, 0 },
    { "scan LTC",                     0x17e000, 0x100, 0 },
    { "scan PTHERM",                  0x020000, 0x200, 0 },
    { "scan PFUSE (read only)",       0x021000, 0x200, 0 },
    { "scan PCLOCK / PLLs",           0x137000, 0x400, 0 },
    { "scan PFIFO (engine disabled)", 0x002000, 0x400, 0 },
    { "scan PBDMA",                   0x040000, 0x200, 0 },
    { "scan PFIFO (engine enabled)",  0x002000, 0x400, GM20B_PMC_ENABLE_PFIFO },
    { "scan PRAMIN window",           0x700000, 0x100, GM20B_PMC_ENABLE_PFIFO },
    { "scan PGRAPH",                  0x400000, 0x400, GM20B_PMC_ENABLE_GR },
    { "scan GPC broadcast",           0x418000, 0x400, GM20B_PMC_ENABLE_GR },
    { "scan GPC0",                    0x500000, 0x400, GM20B_PMC_ENABLE_GR },
    { "scan GPC0 TPC0",               0x504000, 0x400, GM20B_PMC_ENABLE_GR },
    { "scan copy engine 0",           0x104000, 0x400, 0 },
    { "scan FBPA",                    0x9a0000, 0x200, 0 },
};

#define MC_FLUSH_CTRL   0x70019970u     /* memory controller flush, as GpuProbe logs it */
#define MC_FLUSH_STATUS 0x70019974u

/* Read only, after the ring is up. PMC_ENABLE is put back at the end. */
static void survey(const gm20b_io *io)
{
    uint32_t enable0 = gm20b_rd(io, GM20B_PMC_ENABLE), t0, u0, last = 0, i;

    SAY("survey: PMC_ENABLE", enable0);
    SAY("survey: PRI ring status", gm20b_rd(io, GM20B_PRIV_STATUS));
    SAY("survey: CAR RST_X", io->read32(io->ctx, T210_RST_X));
    SAY("survey: CAR CLK_ENB_X", io->read32(io->ctx, T210_CLK_ENB_X));
    SAY("survey: CAR PLLP_OUT5", io->read32(io->ctx, T210_PLLP_OUT5));
    SAY("survey: PMC GPU_RG_CNTRL (clamp)", io->read32(io->ctx, T210_GPU_RG_CNTRL));
    SAY("survey: MC flush ctrl", io->read32(io->ctx, MC_FLUSH_CTRL));
    SAY("survey: MC flush status", io->read32(io->ctx, MC_FLUSH_STATUS));

    /* PTIMER twice, 1 ms apart: a changing value shows the GPU clock domain is running */
    t0 = gm20b_rd(io, GM20B_PTIMER_TIME_0);
    io->delay_us(io->ctx, 1000);
    u0 = gm20b_rd(io, GM20B_PTIMER_TIME_0);
    SAY("survey: PTIMER TIME_0 first", t0);
    SAY("survey: PTIMER TIME_0 after 1 ms", u0);
    SAY("survey: PTIMER TIME_0 delta", u0 - t0);

    for (i = 0; i < sizeof(survey_blocks) / sizeof(survey_blocks[0]); i++) {
        if (survey_blocks[i].enable != last) {          /* the bits this block needs, on top of the saved value */
            gm20b_wr(io, GM20B_PMC_ENABLE, enable0 | survey_blocks[i].enable);
            io->delay_us(io->ctx, 100);
            last = survey_blocks[i].enable;
        }
        gm20b_dump_block(io, survey_blocks[i].name, survey_blocks[i].base, survey_blocks[i].len, 0);
    }
    gm20b_wr(io, GM20B_PMC_ENABLE, enable0);
    SAY("survey: PMC_ENABLE restored", gm20b_rd(io, GM20B_PMC_ENABLE));
}

gm20b_status gm20b_tool_run(const gm20b_io *io, int mode, uint32_t *boot0)
{
    gm20b_saved saved;
    gm20b_status st, r;

    *boot0 = 0;
    /* A bad mode must not power the GPU: gm20b_win_run() hands the caller's integer straight to this function. */
    if (mode < GM20B_MODE_DRY || mode > GM20B_MODE_SURVEY) { st = GM20B_ERR_BAD_ARG; goto done; }
    SAY("target: Erista (Tegra210) only; Mariko is not supported", 0);
    st = gm20b_power_probe(io, &saved);
    if (st != GM20B_OK) goto done;
    if (mode == GM20B_MODE_DRY) { SAY("dry run: checks passed, nothing changed", 0); goto done; }

    st = gm20b_power_on(io, &saved, boot0);
    if (st != GM20B_OK) goto done;

    if (!gm20b_boot0_is_gm20b(*boot0)) {
        SAY("not a GM20B id, skipping the rest", *boot0);
        st = GM20B_ERR_NO_ANSWER;
    } else if (mode >= GM20B_MODE_INFO) {
        inventory(io);
        if (mode == GM20B_MODE_FALCON || mode == GM20B_MODE_DUMP)
            if (gm20b_falcon_selftest(io, GM20B_FALCON_PMU, GM20B_PMC_ENABLE_PMU) != GM20B_OK)
                st = GM20B_ERR_FALCON_NO_RUN;
        if (mode == GM20B_MODE_RING || mode == GM20B_MODE_MMIO || mode == GM20B_MODE_SURVEY) gm20b_privring_init(io);
        if (mode == GM20B_MODE_SURVEY) survey(io);
        if (mode == GM20B_MODE_MMIO) {                               /* try both, whatever the first one does */
            if (gm20b_falcon_mmio(io, GM20B_FALCON_FECS, fecs_ops, COUNT(fecs_ops)) != GM20B_OK) st = GM20B_ERR_FALCON_NO_RUN;
            if (gm20b_falcon_mmio(io, GM20B_FALCON_GPCCS, gpccs_ops, COUNT(gpccs_ops)) != GM20B_OK) st = GM20B_ERR_FALCON_NO_RUN;
        }
        if (mode == GM20B_MODE_FECS || mode == GM20B_MODE_RING) {   /* try both, whatever the first one does */
            if (gm20b_falcon_selftest(io, GM20B_FALCON_FECS, GM20B_PMC_ENABLE_GR) != GM20B_OK) st = GM20B_ERR_FALCON_NO_RUN;
            if (gm20b_falcon_selftest(io, GM20B_FALCON_GPCCS, GM20B_PMC_ENABLE_GR) != GM20B_OK) st = GM20B_ERR_FALCON_NO_RUN;
        }
        if (mode == GM20B_MODE_DUMP) dump_all(io);
    }
    r = gm20b_power_off(io, &saved);
    if (r != GM20B_OK) st = r;

done:
    if (io->log) {
        static const char head[] = "RESULT: ";
        /* a dry run changes nothing, so "OK" would read as if something had been done: same wording as the GpuPing 0.8 log */
        const char *n = (mode == GM20B_MODE_DRY && st == GM20B_OK) ? "CHECKS_PASSED (dry run)" : gm20b_status_name(st);
        char line[64];
        unsigned k = 0;

        while (head[k]) { line[k] = head[k]; k++; }
        while (*n && k < sizeof line - 1) line[k++] = *n++;
        line[k] = 0;
        io->log(io->ctx, line, *boot0);     /* value = BOOT_0, as gm20b_tool.h says */
    }
    return st;
}

/* SPDX-License-Identifier: GPL-2.0-only
 * SPDX-FileCopyrightText: 2026 steck0714
 * Author: steck0714 (dumped the GM20B registers and recorded the logs on a real Erista console)
 * See gm20b_tool.h. Flow and results follow GpuPing 0.8 (Erista): see docs/STATUS.md. */
#include "gm20b_tool.h"
#include "gm20b_power.h"

#define SAY(s, v) do { if (io->log) io->log(io->ctx, (s), (v)); } while (0)

static const char *const names[] = { "dry", "go", "info", "falcon", "dump", "fecs", "ring", "mmio", "survey", "soc" };

/* Register offsets from BAR0 that each Falcon is asked to reach (same lists as GpuPing 0.9.3, which ran on the console: 20 and 13 entries).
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
    { 0x400080, 0 }, { 0x400088, 0 }, { 0x504038, 0 },                  /* non-zero for the host in survey: window vs host (matched on 12/20) */
    { 0x405000, 0 }, { 0x410000, 0 }, { 0x501000, 0 }, { 0x503000, 0 }, /* 12/25: the Falcon sees the same as the host, errors included */
};
static const gm20b_mmio_op gpccs_ops[] = {
    { 0x000000, 0 },
    { 0x41a800 | GM20B_MMIO_WRITE, 0x24681357 }, { 0x41a800, 0 },       /* GPCCS scratch, address as nouveau uses it */
    { 0x502800, 0 }, { 0x502608, 0 },
    { 0x009400, 0 },                                                    /* PTIMER from the per-cluster Falcon */
    { 0x500380, 0 }, { 0x504038, 0 }, { 0x400080, 0 },                  /* GPC0 / TPC0 / PGRAPH, window vs host (matched on 12/20) */
    { 0x405000, 0 }, { 0x410000, 0 }, { 0x501000, 0 }, { 0x503000, 0 },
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
 * of GpuPing 0.9.3 (it ran on the console without a hang, 12/25). */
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
    { "scan PBDMA (PFIFO enabled)",   0x040000, 0x200, GM20B_PMC_ENABLE_PFIFO },   /* all errors while PFIFO was off */
    { "scan PRAMIN window",           0x700000, 0x100, GM20B_PMC_ENABLE_PFIFO },
    { "scan PGRAPH",                  0x400000, 0x400, GM20B_PMC_ENABLE_GR },
    { "scan GPC broadcast",           0x418000, 0x400, GM20B_PMC_ENABLE_GR },
    { "scan GPC0",                    0x500000, 0x400, GM20B_PMC_ENABLE_GR },
    { "scan GPC0 TPC0",               0x504000, 0x400, GM20B_PMC_ENABLE_GR },
    { "scan GPC0 TPC1",               0x504800, 0x400, GM20B_PMC_ENABLE_GR },      /* TPC stride 0x800; GM20B reports 2 TPCs */
    { "scan GPC0 (0x500400)",         0x500400, 0x400, GM20B_PMC_ENABLE_GR },
    { "scan GPC0 (0x502000)",         0x502000, 0x400, GM20B_PMC_ENABLE_GR },
    { "scan GPC0 (0x502400)",         0x502400, 0x400, GM20B_PMC_ENABLE_GR },
    { "scan GPC0 TPC0 (0x504400)",    0x504400, 0x400, GM20B_PMC_ENABLE_GR },
    { "scan PGRAPH (cont.)",          0x400400, 0x400, GM20B_PMC_ENABLE_GR },
    { "scan PGRAPH front end",        0x404000, 0x400, GM20B_PMC_ENABLE_GR },
    { "scan PGRAPH 0x406000",         0x406000, 0x400, GM20B_PMC_ENABLE_GR },
    { "scan PGRAPH 0x407000",         0x407000, 0x400, GM20B_PMC_ENABLE_GR },
    { "scan PGRAPH 0x408000",         0x408000, 0x400, GM20B_PMC_ENABLE_GR },
    { "scan PFB MMU",                 0x100c00, 0x400, 0 },                        /* 0x100000-0x1003ff were all 0xBADF1100 */
    { "scan copy engine 0",           0x104000, 0x400, 0 },
    { "scan FBPA",                    0x9a0000, 0x200, 0 },
    /* 12/25 (GpuPing 0.9.3, ran on the console). 0x405000 reads errors only; the other three are readable. */
    { "scan PGRAPH 0x405000",         0x405000, 0x400, GM20B_PMC_ENABLE_GR },
    { "scan PGRAPH 0x410000",         0x410000, 0x400, GM20B_PMC_ENABLE_GR },
    { "scan GPC0 (0x501000)",         0x501000, 0x400, GM20B_PMC_ENABLE_GR },
    { "scan GPC0 (0x503000)",         0x503000, 0x400, GM20B_PMC_ENABLE_GR },
    /* PTOP 0x8000000F = copy engine 2 at 0x106000, reset bit 21 (clear in PMC_ENABLE 0xC0012020). Errors even with the bit set. */
    { "scan copy engine 2",           0x106000, 0x400, GM20B_PMC_ENABLE_CE2 },
};

/* Which other Falcons answer? Three control registers each, never the code / data ports. No engine is enabled, so an
 * error value means "absent or disabled". 12/25: all six read errors (0xBADF1100, and 0xBAD00100 at 0x110000). */
static const uint32_t falcon_probe[] = { 0x084000, 0x085000, 0x086000, 0x087000, 0x110000, 0x840000 };

static void probe_falcons(const gm20b_io *io)
{
    static const uint32_t regs[] = { 0x100, 0x108, 0x12c };
    uint32_t i, k, a;

    for (i = 0; i < sizeof(falcon_probe) / sizeof(falcon_probe[0]); i++)
        for (k = 0; k < sizeof(regs) / sizeof(regs[0]); k++) {
            a = GM20B_BAR0 + falcon_probe[i] + regs[k];
            SAY("probe: reading", a);
            SAY("probe: value", io->read32(io->ctx, a));
        }
}

/* The three copy engines: one read with nothing enabled, then only that engine's PMC_ENABLE bit and a scan, bit put back.
 * 12/25: CE2 (bit 21) sticks but its registers still read 0xBADF5040; the CE0 / CE1 bits (6 / 7, an earlier generation's, from memory)
 * do NOT stick in PMC_ENABLE. Very last: a hang loses nothing. */
static void ce_probe(const gm20b_io *io)
{
    static const struct { const char *name; uint32_t base, bit; } ce[] = {
        { "ce2: scan", 0x106000, 21 }, { "ce0: scan", 0x104000, 6 }, { "ce1: scan", 0x105000, 7 },
    };
    uint32_t enable0 = gm20b_rd(io, GM20B_PMC_ENABLE), i;

    for (i = 0; i < sizeof(ce) / sizeof(ce[0]); i++) {
        SAY("ce: reading with nothing enabled", GM20B_BAR0 + ce[i].base);
        SAY("ce: value", gm20b_rd(io, ce[i].base));
        SAY("ce: enable bit", ce[i].bit);
        gm20b_wr(io, GM20B_PMC_ENABLE, enable0 | (1u << ce[i].bit));
        io->delay_us(io->ctx, 100);
        SAY("ce: PMC_ENABLE read back", gm20b_rd(io, GM20B_PMC_ENABLE));
        gm20b_dump_block(io, ce[i].name, ce[i].base, 0x400, 0);
        gm20b_wr(io, GM20B_PMC_ENABLE, enable0);
        SAY("ce: PMC_ENABLE restored", gm20b_rd(io, GM20B_PMC_ENABLE));
    }
}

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
    t0 = gm20b_rd(io, GM20B_PTIMER_TIME_0); io->delay_us(io->ctx, 10000); u0 = gm20b_rd(io, GM20B_PTIMER_TIME_0);
    SAY("survey: PTIMER TIME_0 delta over 10 ms", u0 - t0);
    t0 = gm20b_rd(io, GM20B_PTIMER_TIME_0); io->delay_us(io->ctx, 100000); u0 = gm20b_rd(io, GM20B_PTIMER_TIME_0);
    SAY("survey: PTIMER TIME_0 delta over 100 ms", u0 - t0);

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
    probe_falcons(io);      /* least certain steps last */
    ce_probe(io);
}

/* ---- soc: the units around the GPU that rendering needs (display, Host1x, memory controller) -----------------------
 * Read only, and the GPU is not powered. A unit's registers are read only if its power partition is on, its clock is
 * enabled and its reset is released; otherwise the state is logged and the unit is skipped (an unclocked Tegra unit
 * can hang the CPU). Add a unit with one line of soc_units[]. Same tables as GpuPing 0.9.3. On the console (0.9.2)
 * display A / DSI and the state-only lines have run; 12/25: display B, DSI-B, VIC, NVDEC and NVJPG were skipped by the gate (clock off or reset held), SOR0 froze the console.
 * Partition numbers follow Linux tegra powergate (T210) and are unchecked on this console; the CAR clock / reset bits
 * match the reset numbers in Linux's tegra210.dtsi (DC-B 26, DSIB 82, VIC 178, SOR0 182, SOR1 183, NVDEC 194, NVJPG 195,
 * Host1x 28). The "unit power / clock / reset" log line is the fact; reading the registers is a guess on top of it. */
#define PMC_PWRGATE_STATUS 0x7000e438u
#define CAR_BASE_ADDR      0x60006000u
#define NO_PARTITION       0xffu
typedef struct { const char *name; uint32_t base, len, partition, en_off, rst_off, bit; } soc_unit;
static const soc_unit soc_units[] = {
    { "soc: display controller A", 0x54200000u, 0x200, 18,           0x10,  0x04,  27 },
    { "soc: DSI",                  0x54300000u, 0x100, 18,           0x14,  0x08,  16 },
    /* 12/25: the first five were skipped by the gate (clock off / reset held); see SOR0 below. A hang is located by the last "soc: reading" line. */
    { "soc: display controller B", 0x54240000u, 0x100, 19,           0x10,  0x04,  26 },
    { "soc: DSI-B",                0x54400000u, 0x100, 19,           0x18,  0x0c,  18 },
    { "soc: VIC",                  0x54340000u, 0x100, 23,           0x360, 0x358, 18 },
    { "soc: NVDEC",                0x54480000u, 0x100, 25,           0x364, 0x35c, 2 },
    { "soc: NVJPG",                0x54380000u, 0x100, 26,           0x364, 0x35c, 3 },
    /* 12/25 (0.9.3 on the console): SOR0 passed power / clock / reset (0x110) and the console froze on its FIRST register
     * (0x54540000). So the gate check does not make a unit safe, again. State only until the cause is known; SOR1 never ran. */
    { "soc: SOR0 (state only)",    0x54540000u, 0,     17,           0x360, 0x358, 22 },
    { "soc: SOR1 (state only)",    0x54580000u, 0,     17,           0x360, 0x358, 23 },
    /* len 0 = state only. 12/20 (0.9.1): scanning Host1x from its base froze the console between +0x8 and +0xff. */
    { "soc: Host1x (state only)",  0x50000000u, 0,     NO_PARTITION, 0x10,  0x04,  28 },
};
static const struct { const char *name; uint32_t enable, reset; } soc_car[] = {
    { "L", 0x10, 0x04 }, { "H", 0x14, 0x08 }, { "U", 0x18, 0x0c }, { "V", 0x360, 0x358 },
    { "W", 0x364, 0x35c }, { "X", 0x280, 0x28c }, { "Y", 0x298, 0x2a4 },
};
/* Host1x single registers only (Linux host1x05: sync registers at +0x2100, channel N at N * 0x4000). Not run on a console yet: the 12/25 run froze on SOR0 before it. */
static const uint32_t host1x_probe[] = {
    0x500021acu, 0x500022a4u, 0x500022a8u, 0x500022bcu, 0x50002700u,
    0x50003080u, 0x50003084u, 0x50003088u, 0x5000308cu,
};

/* One register per log line BEFORE the read, so a hang names the exact address. */
static void soc_careful(const gm20b_io *io, uint32_t base, uint32_t len)
{
    uint32_t off, v;
    for (off = 0; off < len; off += 4) {
        SAY("soc: reading", base + off);
        v = io->read32(io->ctx, base + off);
        if (v) SAY("soc: value", v);
    }
}

static void soc_survey(const gm20b_io *io)
{
    uint32_t pg = io->read32(io->ctx, PMC_PWRGATE_STATUS), i, on, clk, rst;

    SAY("soc: PMC PWRGATE_STATUS (bit n = partition n on)", pg);
    SAY("soc: partition 18 DIS (display)", (pg >> 18) & 1u);
    SAY("soc: partition 19 DISB", (pg >> 19) & 1u);
    SAY("soc: partition 17 SOR", (pg >> 17) & 1u);
    SAY("soc: partition 23 VIC", (pg >> 23) & 1u);
    SAY("soc: partition 25 NVDEC", (pg >> 25) & 1u);
    SAY("soc: partition 26 NVJPG", (pg >> 26) & 1u);
    SAY("soc: partition 2 VENC", (pg >> 2) & 1u);
    SAY("soc: partition 1 3D (GPU)", (pg >> 1) & 1u);
    for (i = 0; i < sizeof(soc_car) / sizeof(soc_car[0]); i++) {
        SAY(soc_car[i].name, 0);                                  /* which CAR bank the next two lines are */
        SAY("soc: CAR clock enable", io->read32(io->ctx, CAR_BASE_ADDR + soc_car[i].enable));
        SAY("soc: CAR reset (1 = held)", io->read32(io->ctx, CAR_BASE_ADDR + soc_car[i].reset));
    }
    gm20b_dump_block(io, "soc: memory controller", 0x70019000u, 0x200, 0);
    for (i = 0; i < sizeof(soc_units) / sizeof(soc_units[0]); i++) {
        const soc_unit *u = &soc_units[i];
        on  = u->partition == NO_PARTITION ? 1u : (pg >> u->partition) & 1u;
        clk = (io->read32(io->ctx, CAR_BASE_ADDR + u->en_off) >> u->bit) & 1u;
        rst = (io->read32(io->ctx, CAR_BASE_ADDR + u->rst_off) >> u->bit) & 1u;
        SAY(u->name, u->base);
        SAY("soc: unit power / clock / reset", (on << 8) | (clk << 4) | rst);
        if (on && clk && !rst && !u->len) SAY("soc: state only, not read", u->base);
        else if (on && clk && !rst) soc_careful(io, u->base, u->len);
        else SAY("soc: skipped (not powered, not clocked or in reset)", u->base);
    }
    clk = (io->read32(io->ctx, CAR_BASE_ADDR + 0x10) >> 28) & 1u;
    rst = (io->read32(io->ctx, CAR_BASE_ADDR + 0x04) >> 28) & 1u;
    SAY("soc: Host1x sync registers (single reads)", 0x50002100u);
    if (clk && !rst) {
        for (i = 0; i < sizeof(host1x_probe) / sizeof(host1x_probe[0]); i++) {
            SAY("soc: reading", host1x_probe[i]);
            SAY("soc: value", io->read32(io->ctx, host1x_probe[i]));
        }
    } else SAY("soc: skipped (not clocked or in reset)", 0x50002100u);
    SAY("soc: done", 0);
}

gm20b_status gm20b_tool_run(const gm20b_io *io, int mode, uint32_t *boot0)
{
    gm20b_saved saved;
    gm20b_status st, r;

    *boot0 = 0;
    /* A bad mode must not power the GPU: gm20b_win_run() hands the caller's integer straight to this function. */
    if (mode < GM20B_MODE_DRY || mode > GM20B_MODE_SOC) { st = GM20B_ERR_BAD_ARG; goto done; }
    SAY("target: Erista (Tegra210) only; Mariko is not supported", 0);
    if (mode == GM20B_MODE_SOC) {                  /* reads only; the GPU is never powered, so no power probe / restore */
        uint32_t hid = io->read32(io->ctx, T210_HIDREV);
        SAY("HIDREV", hid);
        if ((hid & 0xfff0u) != 0x2110u) { st = GM20B_ERR_WRONG_SOC; goto done; }
        soc_survey(io);
        st = GM20B_OK;
        goto done;
    }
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

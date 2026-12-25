/* SPDX-License-Identifier: GPL-2.0-only   (it links power/, so the test program as a whole is GPL)
 * SPDX-FileCopyrightText: 2026 steck0714
 * Author: steck0714 (dumped the GM20B registers and recorded the logs on a real Erista console)
 * Host-side test with a fake Tegra210 / GM20B. It checks OUR sequencing logic (order of steps, rollback, restore,
 * size decoding) against the behaviour recorded in docs/STATUS.md. It does not prove anything about real hardware. */
#include <stdio.h>
#include <string.h>
#include "gm20b.h"
#include "gm20b_power.h"   /* GPL-2.0-only module; the test links everything */
#include "gm20b_tool.h"

#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
static int fails;

typedef struct {
    uint32_t clk_x, rst_x, rg, pllp, pmc;
    uint8_t i2c[2][256];            /* [0] = rail 0x1c, [1] = PMIC 0x3c */
    uint32_t imem[1024], dmem[1024], imem_ptr, dmem_ptr, uc_ctrl;
    int stop_started, writes, fail_i2c_after;
    int i2c_writes, fail_from, fail_to;     /* I2C writes number [fail_from, fail_to) fail */
    uint32_t boot0, mmio_ctrl;
    int no_start;                   /* the Falcon ignores the start request */
    uint32_t last_ring_regs[4];
    uint32_t pg, en_l, rst_l, en_v, rst_v;       /* soc: PMC power gates, CAR L clock enable / reset */
    int forbidden;                  /* reads of a gated SoC unit: would hang a real console */
    int ring_up;                    /* GPCCS answers only after the PRIV ring init (as on the console) */
} fake;

static const uint8_t ping[] = { 0x01,0x00,0x98,0x12,0x00,0x43,0x21,0x43,0xf1,0x33,0x34,0x57,0xbc,0x23,0x20,0xb5,0x12,0x01,0xf8,0x02 };

static int gpu_up(const fake *f)
{
    return (f->clk_x & T210_GPU_CLK_BITS) == T210_GPU_CLK_BITS && !(f->rst_x & T210_GPU_RST_BIT) && !(f->rg & 1u);
}

static int falcon_base_hit(uint32_t a, uint32_t *off, uint32_t *engine, unsigned *which)
{
    static const struct { uint32_t base, eng; } t[] = {
        { GM20B_FALCON_PMU, GM20B_PMC_ENABLE_PMU }, { GM20B_FALCON_FECS, GM20B_PMC_ENABLE_GR },
        { GM20B_FALCON_GPCCS, GM20B_PMC_ENABLE_GR },
    };
    unsigned i;
    for (i = 0; i < 3; i++)
        if (a >= GM20B_BAR0 + t[i].base && a < GM20B_BAR0 + t[i].base + 0x1000) {
            *off = a - GM20B_BAR0 - t[i].base; *engine = t[i].eng; *which = i; return 1;
        }
    return 0;
}

static uint32_t rd(void *c, uint32_t a)
{
    fake *f = c; uint32_t off, eng; unsigned which;
    switch (a) {
    case T210_HIDREV: return 0x2111;
    case T210_CLK_ENB_H: return 1u << 15;
    case T210_CLK_ENB_X: return f->clk_x;
    case T210_RST_X: return f->rst_x;
    case T210_GPU_RG_CNTRL: return f->rg;
    case T210_PLLP_OUT5: return f->pllp;
    case GM20B_BAR0 + GM20B_BOOT_0: return gpu_up(f) ? f->boot0 : 0xffffffffu;
    case GM20B_BAR0 + GM20B_PMC_ENABLE: return f->pmc;
    case 0x7000e438u: return f->pg;
    case 0x60006004u: return f->rst_l;
    case 0x60006010u: return f->en_l;
    case 0x60006360u: return f->en_v;
    case 0x60006358u: return f->rst_v;
    case 0x60006008u: case 0x6000600cu: case 0x60006018u: case 0x6000635cu:
    case 0x60006364u: case 0x60006298u: case 0x600062a4u: return 0;
    }
    if (a >= 0x54200000u && a < 0x54200200u && (!((f->pg >> 18) & 1) || !((f->en_l >> 27) & 1) || ((f->rst_l >> 27) & 1))) f->forbidden++;
    if (a >= 0x50000000u && a < 0x50004000u && (!((f->en_l >> 28) & 1) || ((f->rst_l >> 28) & 1))) f->forbidden++;
    if (a >= 0x54240000u && a < 0x54600000u && a != 0x54300000u) f->forbidden += (a < 0x54300000u || a >= 0x54340000u);   /* DC-B..SOR1 are gated in the model */
    if (falcon_base_hit(a, &off, &eng, &which)) {
        if (!(f->pmc & eng) || (which == 2 && !f->ring_up)) return 0xbadf3000u;
        switch (off) {
        case FLCN_DMACTL: return 0;
        case FLCN_CAPS: return which == 0 ? 0x400CC060u : which == 1 ? 0x20202060u : 0x20101838u;
        case FLCN_CAPS2: return 5;
        case FLCN_UC_CTRL: return f->uc_ctrl;
        case FLCN_DMEMD: return f->dmem[f->dmem_ptr++];
        }
    }
    return 0;
}

static void wr(void *c, uint32_t a, uint32_t v)
{
    fake *f = c; uint32_t off, eng; unsigned i, which;
    f->writes++;
    switch (a) {
    case T210_CLK_ENB_X_SET: f->clk_x |= v; return;
    case T210_CLK_ENB_X_CLR: f->clk_x &= ~v; return;
    case T210_RST_X_SET: f->rst_x |= v; return;
    case T210_RST_X_CLR: f->rst_x &= ~v; return;
    case T210_GPU_RG_CNTRL: f->rg = v; return;
    case T210_PLLP_OUT5: f->pllp = v; return;
    case GM20B_BAR0 + GM20B_PMC_ENABLE: f->pmc = v; return;
    case GM20B_BAR0 + GM20B_PRIV_12004C: f->last_ring_regs[0] = v; return;
    case GM20B_BAR0 + GM20B_PRIV_122204: f->last_ring_regs[1] = v; f->ring_up = 1; return;
    case GM20B_BAR0 + GM20B_PRIV_122354: f->last_ring_regs[2] = v; return;
    case GM20B_BAR0 + GM20B_PRIV_124320: f->last_ring_regs[3] = v; return;
    }
    if (falcon_base_hit(a, &off, &eng, &which) && (f->pmc & eng) && (which != 2 || f->ring_up)) {
        switch (off) {
        case FLCN_IMEMC: f->imem_ptr = 0; return;
        case FLCN_IMEMD: f->imem[f->imem_ptr++] = v; return;
        case FLCN_DMEMC: f->dmem_ptr = 0; return;
        case FLCN_DMEMD: f->dmem[f->dmem_ptr++] = v; return;
        case FLCN_UC_CTRL: case FLCN_UC_CTRL_A:
            if ((v & FLCN_UC_START) && !f->no_start) {      /* "run": the ping program, or a stand-in for the MMIO program */
                if ((f->imem[0] & 0xffffffu) == 0x490000u) {
                    for (i = 0; i < f->dmem[0]; i++) f->dmem[7 + 4 * i] = f->mmio_ctrl;
                    f->dmem[1] = f->dmem[0];
                    f->dmem[2] = which == 2 ? 0x20101838u : 0x20202060u;
                    f->uc_ctrl |= FLCN_UC_STOPPED;
                    return;
                }
                for (i = 0; i < sizeof(ping); i++)
                    if (((f->imem[i / 4] >> (8 * (i % 4))) & 0xff) != ping[i]) return;
                f->dmem[1] = f->dmem[0] + GM20B_PING_ADD;
                f->uc_ctrl |= FLCN_UC_STOPPED;
            }
            return;
        }
    }
}

static int i2r(void *c, uint8_t d, uint8_t r, uint8_t *v)
{
    fake *f = c;
    if (d != GM20B_I2C_RAIL && d != GM20B_I2C_PMIC) return -1;
    *v = f->i2c[d == GM20B_I2C_PMIC][r];
    return 0;
}

static int i2w(void *c, uint8_t d, uint8_t r, uint8_t v)
{
    fake *f = c;
    int n = f->i2c_writes++;
    if (n >= f->fail_from && n < f->fail_to) return -1;
    if (f->fail_i2c_after == 0) return -1;
    if (f->fail_i2c_after > 0) f->fail_i2c_after--;
    if (d != GM20B_I2C_RAIL && d != GM20B_I2C_PMIC) return -1;
    f->i2c[d == GM20B_I2C_PMIC][r] = v;
    return 0;
}

static void dly(void *c, uint32_t us) { (void)c; (void)us; }

static void init(fake *f)
{
    memset(f, 0, sizeof *f);
    f->clk_x = 0; f->rst_x = T210_GPU_RST_BIT; f->rg = 1; f->pllp = 0x01230000u; f->pmc = 0xC0012020u & ~GM20B_PMC_ENABLE_PMU & ~GM20B_PMC_ENABLE_GR;
    f->i2c[0][GM20B_RAIL_ID1] = GM20B_RAIL_ID_VAL;
    f->i2c[0][GM20B_RAIL_VOUT] = 0x3a; f->i2c[0][GM20B_RAIL_DVS] = 0x3c;
    f->i2c[0][GM20B_RAIL_CTRL1] = 0x90; f->i2c[0][GM20B_RAIL_CTRL2] = 0xa1;
    f->i2c[1][GM20B_PMIC_GPIO6] = 0x02;
    f->fail_i2c_after = -1;
    f->boot0 = 0x12B000A1u;
}

/* ---- values recorded on the Erista console: GpuPing 0.7 logs (2026-12-13) and 0.8 logs (2026-12-19), see docs/STATUS.md, logs/20261219-erista-0.8 ---- */
static void init_erista(fake *f)
{
    init(f);
    f->clk_x = 0x23020780u;                                     /* both GPU clock bits are already on */
    f->pllp  = 0x00030000u;
    f->i2c[0][GM20B_RAIL_VOUT] = 0x3f;  f->i2c[0][GM20B_RAIL_DVS] = 0xbf;
    f->i2c[0][GM20B_RAIL_CTRL1] = 0x02; f->i2c[0][GM20B_RAIL_CTRL2] = 0x9d;
    f->i2c[1][GM20B_PMIC_GPIO6] = 0x02; f->i2c[1][GM20B_PMIC_AME] = 0x1c;
    f->pmc = 0xC0012020u;
    f->uc_ctrl = FLCN_UC_STOPPED;                               /* 0x10 already BEFORE the first start */
}

static struct { char msg[64]; uint32_t value; } seen[2048];
static int nseen;
static void record(void *c, const char *msg, uint32_t value)
{
    (void)c;
    if (nseen < 2048) { strncpy(seen[nseen].msg, msg, 63); seen[nseen].msg[63] = 0; seen[nseen].value = value; nseen++; }
}
static int saw(const char *msg, uint32_t value)
{
    int i;
    for (i = 0; i < nseen; i++) if (!strcmp(seen[i].msg, msg) && seen[i].value == value) return 1;
    return 0;
}
static uint32_t rd_bad00200(void *c, uint32_t a) { (void)c; return a == GM20B_BAR0 ? 0x12B000A1u : 0xBAD00200u; }

static int same_power(const fake *a, const fake *b)
{
    return a->clk_x == b->clk_x && a->rst_x == b->rst_x && a->rg == b->rg && a->pllp == b->pllp &&
           !memcmp(a->i2c, b->i2c, sizeof a->i2c);
}

int main(void)
{
    fake f, orig;
    gm20b_io io = { &f, rd, wr, i2r, i2w, dly, NULL };
    gm20b_saved s;
    gm20b_falcon_info info;
    uint32_t boot0 = 0, ptop[GM20B_PTOP_WORDS];

    /* capacity decoding: the three CAPS values from docs/STATUS.md */
    CHECK(gm20b_falcon_imem_bytes(0x400CC060u) == 24 * 1024 && gm20b_falcon_dmem_bytes(0x400CC060u) == 24 * 1024);
    CHECK(gm20b_falcon_imem_bytes(0x20202060u) == 24 * 1024 && gm20b_falcon_dmem_bytes(0x20202060u) == 4 * 1024);
    CHECK(gm20b_falcon_imem_bytes(0x20101838u) == 14 * 1024 && gm20b_falcon_dmem_bytes(0x20101838u) == 3 * 1024);
    CHECK(gm20b_boot0_is_gm20b(0x12B000A1u) && !gm20b_boot0_is_gm20b(0x12C000A1u));

    /* probe changes nothing */
    init(&f); orig = f;
    CHECK(gm20b_power_probe(&io, &s) == GM20B_OK);
    CHECK(same_power(&f, &orig));

    /* power on -> BOOT_0 -> falcon ping -> off -> everything as before */
    init(&f); orig = f;
    CHECK(gm20b_power_on(&io, &s, &boot0) == GM20B_OK);
    CHECK(boot0 == 0x12B000A1u && s.stage == 7);
    CHECK(f.i2c[0][GM20B_RAIL_VOUT] == (0x3a | 0x80));
    CHECK(gm20b_read_ptop(&io, ptop) == 0);
    CHECK(gm20b_falcon_selftest(&io, GM20B_FALCON_PMU, GM20B_PMC_ENABLE_PMU) == GM20B_OK);
    CHECK(f.pmc == orig.pmc);                                   /* engine bits handed back */
    CHECK(gm20b_falcon_selftest(&io, GM20B_FALCON_FECS, GM20B_PMC_ENABLE_GR) == GM20B_OK);
    gm20b_privring_init(&io);
    CHECK(f.pmc & GM20B_PMC_ENABLE_PRIV);
    CHECK(f.last_ring_regs[0] == 4 && f.last_ring_regs[1] == 2 && f.last_ring_regs[2] == 0x800 && f.last_ring_regs[3] == 0x800);
    CHECK(gm20b_power_off(&io, &s) == GM20B_OK);
    CHECK(same_power(&f, &orig));

    /* engine off -> falcon unreachable */
    init(&f);
    CHECK(gm20b_falcon_probe(&io, GM20B_FALCON_PMU, &info) == GM20B_ERR_FALCON_NOT_READY);

    /* a failing I2C write at each point rolls everything back */
    {
        int k;
        for (k = 0; k < 6; k++) {
            init(&f); orig = f; f.fail_i2c_after = k;
            CHECK(gm20b_power_on(&io, &s, &boot0) == GM20B_ERR_WRITE_FAILED || f.fail_i2c_after == 0);
            f.fail_i2c_after = -1;
            gm20b_power_off(&io, &s);
            CHECK(same_power(&f, &orig));
        }
    }

    /* refusals: wrong rail id, GPU already out of reset, program too big */
    init(&f); f.i2c[0][GM20B_RAIL_ID1] = 0x00;
    CHECK(gm20b_power_probe(&io, &s) == GM20B_ERR_PMIC_MISMATCH);
    init(&f); f.rst_x = 0;
    CHECK(gm20b_power_probe(&io, &s) == GM20B_ERR_NOT_IDLE);
    init(&f); f.i2c[0][GM20B_RAIL_VOUT] = 0x80 | 0x3a;
    CHECK(gm20b_power_probe(&io, &s) == GM20B_ERR_PMIC_MISMATCH);
    init(&f); f.pmc |= GM20B_PMC_ENABLE_PMU;
    {
        static uint8_t big[25 * 1024];
        CHECK(gm20b_falcon_exec(&io, GM20B_FALCON_PMU, big, sizeof big, NULL, 0, NULL, 0, 100) == GM20B_ERR_BAD_ARG);
    }

    /* sizes that would wrap in "words * 4" must be refused, not loaded (DMEM is 24 KiB on the PMU) */
    init(&f); f.pmc |= GM20B_PMC_ENABLE_PMU;
    {
        static uint32_t word;
        uint32_t code = 0;
        CHECK(gm20b_falcon_exec(&io, GM20B_FALCON_PMU, (const uint8_t *)&code, 4, &word, 0x40000001u, &word, 1, 100) == GM20B_ERR_BAD_ARG);
        CHECK(gm20b_falcon_exec(&io, GM20B_FALCON_PMU, (const uint8_t *)&code, 4, &word, 1, &word, 0x40000001u, 100) == GM20B_ERR_BAD_ARG);
    }
    /* every status has a real name */
    {
        int k;
        for (k = 0; k <= (int)GM20B_ERR_BAD_ARG; k++) CHECK(gm20b_status_name((gm20b_status)k)[0] != '?');
        CHECK(gm20b_status_name((gm20b_status)99)[0] == '?');
    }

    /* powered, but BOOT_0 is not a GM20B: must not be reported as OK, and power must be put back */
    init(&f); orig = f; f.boot0 = 0xbadf1234u;
    CHECK(gm20b_tool_run(&io, GM20B_MODE_GO, &boot0) == GM20B_ERR_NO_ANSWER);
    CHECK(same_power(&f, &orig));
    init(&f); orig = f; f.boot0 = 0xbadf1234u;
    CHECK(gm20b_tool_run(&io, GM20B_MODE_INFO, &boot0) == GM20B_ERR_NO_ANSWER);
    CHECK(same_power(&f, &orig));

    /* one transient I2C failure while powering off (write 5 = first restore write): retried, rail ends up off */
    init(&f); orig = f; f.fail_from = 5; f.fail_to = 6;
    CHECK(gm20b_tool_run(&io, GM20B_MODE_GO, &boot0) == GM20B_OK);
    CHECK(same_power(&f, &orig));
    /* a failure during power-on followed by a transient failure in the rollback */
    init(&f); orig = f; f.fail_from = 2; f.fail_to = 4;
    CHECK(gm20b_tool_run(&io, GM20B_MODE_GO, &boot0) == GM20B_ERR_WRITE_FAILED);
    CHECK(same_power(&f, &orig));
    /* a permanent failure is still reported, after a bounded number of tries */
    init(&f); f.fail_from = 5; f.fail_to = 1000000;
    CHECK(gm20b_tool_run(&io, GM20B_MODE_GO, &boot0) == GM20B_ERR_RESTORE_FAILED);
    CHECK(f.i2c_writes < 100);

    /* MMIO window: an access that is still pending when the program gives up is a failure */
    {
        static const gm20b_mmio_op op = { 0x409800, 0 };
        init(&f);
        CHECK(gm20b_falcon_mmio(&io, GM20B_FALCON_FECS, &op, 1) == GM20B_OK);
        init(&f); f.mmio_ctrl = 0x80000000u;
        CHECK(gm20b_falcon_mmio(&io, GM20B_FALCON_FECS, &op, 1) == GM20B_ERR_FALCON_NO_RUN);
    }

    /* power on / off from the recorded state: same values at every step as logs/20261219-erista-0.8/2-go.txt, and the same state afterwards */
    {
        gm20b_io lio = io;
        lio.log = record;
        init_erista(&f); orig = f; nseen = 0;
        CHECK(gm20b_tool_run(&lio, GM20B_MODE_GO, &boot0) == GM20B_OK);
        CHECK(same_power(&f, &orig));
        CHECK(saw("saved CLK_ENB_X", 0x23020780u));
        CHECK(saw("saved PLLP_OUT5", 0x00030000u));
        CHECK(saw("step 1: rail CONTROL1/2", 0xB0C1u));
        CHECK(saw("step 2: both voltage slots, enable bit", 0xBFu));
        CHECK(saw("step 3: GPIO6 high", 0x09u));
        CHECK(saw("step 4: PLLP_OUT5 204 MHz", 0x02070000u));
        CHECK(saw("step 5: GPU clocks on", 0x21000000u));
        CHECK(saw("step 7: release reset with the gate clock stopped", 0x01000000u));
        CHECK(saw("BOOT_0", 0x12B000A1u));
        CHECK(saw("restore from stage", 7));
    }

    /* UC_CTRL already reads STOPPED before the start, so STOPPED alone proves nothing: a Falcon that never
     * starts must still be caught by the callers that check what the program wrote */
    init_erista(&f); f.no_start = 1;
    CHECK(gm20b_falcon_selftest(&io, GM20B_FALCON_PMU, GM20B_PMC_ENABLE_PMU) == GM20B_ERR_FALCON_NO_RUN);
    init_erista(&f); f.no_start = 1;
    {
        static const gm20b_mmio_op op = { 0x409800, 0 };
        CHECK(gm20b_falcon_mmio(&io, GM20B_FALCON_FECS, &op, 1) == GM20B_ERR_FALCON_NO_RUN);
    }
    init_erista(&f); f.no_start = 1;
    {
        uint32_t code = 0, in = 123, out = 0;
        /* documents the limitation of the raw call: OK, with the input still sitting in DMEM */
        CHECK(gm20b_falcon_exec(&io, GM20B_FALCON_PMU, (const uint8_t *)&code, 4, &in, 1, &out, 1, 100) == GM20B_OK);
        CHECK(out == 123);
    }

    /* 5-dump.txt: unimplemented PMC offsets read 0xBAD00200; those are error reads, not register values */
    {
        gm20b_io dio = io;
        dio.read32 = rd_bad00200; dio.log = record; nseen = 0;
        gm20b_dump_block(&dio, "dump PMC", 0, 0x40, 1);
        CHECK(saw("first error value", 0xBAD00200u));
        CHECK(saw("error reads in block", 15));
        CHECK(!saw("reg 5700000c", 0xBAD00200u));
    }

    /* ring / fecs modes against logs/20261219-erista-0.8 (6-fecs.txt, 7-ring.txt): without the ring GPCCS does not answer and the
     * run ends FALCON_DID_NOT_RUN; with the ring both FECS and GPCCS run. PMC_ENABLE is back at 0xC0012020 either way. */
    {
        gm20b_io lio = io;
        lio.log = record;
        init_erista(&f); orig = f; nseen = 0;
        CHECK(gm20b_tool_run(&lio, GM20B_MODE_FECS, &boot0) == GM20B_ERR_FALCON_NO_RUN);
        CHECK(same_power(&f, &orig) && f.pmc == 0xC0012020u);
        init_erista(&f); orig = f; nseen = 0;
        CHECK(gm20b_tool_run(&lio, GM20B_MODE_RING, &boot0) == GM20B_OK);
        CHECK(same_power(&f, &orig) && f.pmc == 0xC0012020u);
        CHECK(f.last_ring_regs[0] == 4 && f.last_ring_regs[1] == 2 && f.last_ring_regs[2] == 0x800 && f.last_ring_regs[3] == 0x800);
        CHECK(saw("ring: status 0x120058", 0));
    }

    /* 5-dump.txt: with falcon != 0 the reads at +0x64 and +0x180..+0x1ff are skipped, so a block that reads only errors
     * reports 256 - 33 = 223 (0xDF, the FECS and GPCCS count in the log) and 1024 - 33 = 991 for the 0x1000 PMU block */
    {
        gm20b_io dio = io;
        dio.read32 = rd_bad00200; dio.log = record;
        nseen = 0;
        gm20b_dump_block(&dio, "dump FECS falcon", GM20B_FALCON_FECS, 0x400, 1);
        CHECK(saw("error reads in block", 0xDF));
        nseen = 0;
        gm20b_dump_block(&dio, "dump PMC", 0, 0x400, 1);          /* PMC is dumped with the same skips, see dump_all() */
        CHECK(saw("error reads in block", 222));                 /* 223 minus BOOT_0 at +0, which the fake answers */
    }

    /* 1-dry.txt: a dry run ends with "CHECKS_PASSED (dry run)" and BOOT_0 = 0, and changes nothing */
    {
        gm20b_io lio = io;
        lio.log = record;
        init_erista(&f); orig = f; nseen = 0;
        CHECK(gm20b_tool_run(&lio, GM20B_MODE_DRY, &boot0) == GM20B_OK);
        CHECK(boot0 == 0 && same_power(&f, &orig) && f.writes == 0);
        CHECK(saw("RESULT: CHECKS_PASSED (dry run)", 0));
        init_erista(&f); nseen = 0;
        CHECK(gm20b_tool_run(&lio, GM20B_MODE_GO, &boot0) == GM20B_OK);
        CHECK(saw("RESULT: OK", 0x12B000A1u));
    }

    /* 8-mmio.txt / 9-survey.txt (GpuPing 0.9): modes by name, survey read-only and PMC_ENABLE handed back, mmio runs
     * the 20 + 13 entries of the 0.9.3 lists */
    {
        gm20b_io lio = io;
        lio.log = record;
        CHECK(gm20b_mode_from_name("survey") == GM20B_MODE_SURVEY && gm20b_mode_from_name("mmio") == GM20B_MODE_MMIO);
        CHECK(!strcmp(gm20b_mode_name(GM20B_MODE_SURVEY), "survey") && gm20b_mode_from_name("surveyx") < 0);
        init_erista(&f); orig = f; nseen = 0;
        CHECK(gm20b_tool_run(&lio, GM20B_MODE_SURVEY, &boot0) == GM20B_OK);
        CHECK(same_power(&f, &orig) && f.pmc == orig.pmc);
        CHECK(saw("survey: PMC_ENABLE restored", 0xC0012020u));
        CHECK(saw("scan FBPA", 0x579A0000u) && saw("scan GPC0 TPC0", 0x57504000u) && saw("RESULT: OK", 0x12B000A1u));
        init_erista(&f); orig = f; nseen = 0;
        CHECK(gm20b_tool_run(&lio, (int)GM20B_MODE_SOC + 1, &boot0) == GM20B_ERR_BAD_ARG && f.writes == 0);
        init_erista(&f); orig = f; nseen = 0;
        CHECK(gm20b_tool_run(&lio, GM20B_MODE_MMIO, &boot0) == GM20B_OK);
        CHECK(same_power(&f, &orig) && saw("mmio: entries finished", 20) && saw("mmio: entries finished", 13));
    }

    /* soc (GpuPing 0.9.2/0.9.3, 9-soc.txt): modes by name, reads only, the GPU is never powered, gated units are never read */
    {
        gm20b_io lio = io;
        lio.log = record;
        CHECK(gm20b_mode_from_name("soc") == GM20B_MODE_SOC && !strcmp(gm20b_mode_name(GM20B_MODE_SOC), "soc"));
        init_erista(&f); orig = f; nseen = 0; f.pg = 0x3FFEC14Du; f.en_l = 0x18000000u;    /* DIS on, clocks of display A and Host1x on */
        CHECK(gm20b_tool_run(&lio, GM20B_MODE_SOC, &boot0) == GM20B_OK);
        CHECK(f.writes == 0 && !f.forbidden && boot0 == 0 && same_power(&f, &orig));
        CHECK(saw("soc: PMC PWRGATE_STATUS (bit n = partition n on)", 0x3FFEC14Du) && saw("soc: done", 0) && saw("RESULT: OK", 0));
        CHECK(saw("soc: reading", 0x542001fcu) && saw("soc: state only, not read", 0x50000000u) && saw("soc: reading", 0x5000308cu));
        /* 12/25: SOR0 passed power / clock / reset and froze the console on its first register: it must be logged, never read */
        init_erista(&f); nseen = 0; f.pg = 0x3FFEC14Du; f.en_l = 0x18000000u; f.en_v = 3u << 22; f.rst_v = 0;
        CHECK(gm20b_tool_run(&lio, GM20B_MODE_SOC, &boot0) == GM20B_OK && !f.forbidden && f.writes == 0);
        CHECK(saw("soc: unit power / clock / reset", 0x110u) && saw("soc: state only, not read", 0x54540000u) && saw("soc: state only, not read", 0x54580000u));
        init_erista(&f); nseen = 0; f.pg = 0; f.en_l = 0x18000000u;                          /* display partition off: skipped, not read */
        CHECK(gm20b_tool_run(&lio, GM20B_MODE_SOC, &boot0) == GM20B_OK && !f.forbidden && f.writes == 0);
        CHECK(saw("soc: skipped (not powered, not clocked or in reset)", 0x54200000u));
        init_erista(&f); nseen = 0; f.pg = 0x3FFEC14Du; f.en_l = 0x18000000u; f.rst_l = 0x18000000u;   /* held in reset */
        CHECK(gm20b_tool_run(&lio, GM20B_MODE_SOC, &boot0) == GM20B_OK && !f.forbidden);
        CHECK(saw("soc: skipped (not clocked or in reset)", 0x50002100u));
        init_erista(&f); nseen = 0; f.pg = 0x3FFEC14Du; f.en_l = 0x18000000u;
        CHECK(gm20b_tool_run(&lio, (int)GM20B_MODE_SOC + 1, &boot0) == GM20B_ERR_BAD_ARG && f.writes == 0);
        init_erista(&f); nseen = 0;
        CHECK(gm20b_tool_run(&lio, GM20B_MODE_SURVEY, &boot0) == GM20B_OK);
        CHECK(saw("survey: PTIMER TIME_0 delta over 10 ms", 0));
        CHECK(saw("scan copy engine 2", 0x57106000u) && saw("probe: reading", 0x5708412Cu) && saw("ce2: scan", 0x57106000u) && saw("ce: enable bit", 21));
        CHECK(saw("scan PFB MMU", 0x57100c00u) && saw("scan GPC0 TPC1", 0x57504800u) && saw("scan PBDMA (PFIFO enabled)", 0x57040000u));
    }

    printf(fails ? "%d FAILED\n" : "all tests passed\n", fails);
    return fails != 0;
}

/* SPDX-License-Identifier: GPL-2.0-only
 * SPDX-FileCopyrightText: 2026 steck0714
 * Author: steck0714 (dumped the GM20B registers and recorded the logs on a real Erista console)
 * Linux user-space front end: physical MMIO through /dev/mem, Tegra I2C5 driven directly (same code as UEFI / Windows).
 *
 *   sudo ./gm20b_linux [dry|go|info|falcon|dump|fecs|ring|mmio|survey|soc]      (default: dry, which changes nothing)
 *
 * Needs root and a kernel that allows /dev/mem for these ranges (CONFIG_STRICT_DEVMEM off or iomem=relaxed).
 * Do NOT run it while the kernel's own Tegra GPU / I2C driver owns the hardware: gm20b_power_probe refuses when the
 * GPU is not in reset and clamped, but the I2C5 controller is driven directly here with no coordination.
 * Boot to a state where nvgpu / nouveau is not loaded and nothing else uses I2C5 (e.g. blacklist them).
 * Log: stdout and, if given, the file named by GM20B_LOG. */
#define _POSIX_C_SOURCE 200809L   /* nanosleep, fileno, fsync under -std=c99 */
#define _FILE_OFFSET_BITS 64
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include "gm20b_tool.h"
#include "tegra_i2c.h"

/* Every window is mapped before anything is written, so a mapping failure cannot stop a run with the GPU powered. */
static const struct { uint32_t base, len; int optional; } win[] = {
    { 0x57000000u, 0x01000000u, 0 },   /* GPU BAR0 */
    { 0x60006000u, 0x1000u, 0 },       /* clock and reset */
    { 0x70000000u, 0x1000u, 0 },       /* HIDREV */
    { 0x7000d000u, 0x1000u, 0 },       /* I2C5 */
    { 0x7000e000u, 0x1000u, 0 },       /* PMC */
    /* Windows for the soc mode (and the MC flush lines of survey). Optional: if the kernel refuses one, only the reads
     * that need it return 0xffffffff, and the other modes are not affected. */
    { 0x70019000u, 0x1000u, 1 },       /* memory controller */
    { 0x50000000u, 0x4000u, 1 },       /* Host1x (sync registers and channel 0 at +0x3000) */
    { 0x54200000u, 0x1000u, 1 },       /* display controller A */
    { 0x54240000u, 0x1000u, 1 },       /* display controller B */
    { 0x54300000u, 0x1000u, 1 },       /* DSI */
    { 0x54340000u, 0x1000u, 1 },       /* VIC */
    { 0x54380000u, 0x1000u, 1 },       /* NVJPG */
    { 0x54400000u, 0x1000u, 1 },       /* DSI-B */
    { 0x54480000u, 0x1000u, 1 },       /* NVDEC */
    { 0x54540000u, 0x1000u, 1 },       /* SOR0 */
    { 0x54580000u, 0x1000u, 1 },       /* SOR1 */
};
#define NWIN (sizeof win / sizeof win[0])

typedef struct {
    int fd;
    FILE *log;
    volatile uint32_t *map[NWIN];
    t210_i2c i2c;
} dev;

static int map_all(dev *d)
{
    unsigned i;
    for (i = 0; i < NWIN; i++) {
        void *p = mmap(NULL, win[i].len, PROT_READ | PROT_WRITE, MAP_SHARED, d->fd, (off_t)win[i].base);
        if (p == MAP_FAILED) {
            perror("mmap /dev/mem");
            if (!win[i].optional) return -1;
            fprintf(stderr, "(optional window 0x%08x skipped)\n", win[i].base);
            continue;
        }
        d->map[i] = p;
    }
    return 0;
}

static volatile uint32_t *reg_ptr(dev *d, uint32_t addr)
{
    unsigned i;
    for (i = 0; i < NWIN; i++)
        if (d->map[i] && addr - win[i].base < win[i].len) return d->map[i] + ((addr - win[i].base) >> 2);
    return NULL;
}

static uint32_t rd32(void *c, uint32_t a) { volatile uint32_t *r = reg_ptr(c, a); return r ? *r : 0xffffffffu; }
static void wr32(void *c, uint32_t a, uint32_t v) { volatile uint32_t *r = reg_ptr(c, a); if (r) *r = v; __sync_synchronize(); }

static void delay(void *c, uint32_t us)
{
    struct timespec ts;
    (void)c;
    ts.tv_sec = us / 1000000u;
    ts.tv_nsec = (long)(us % 1000000u) * 1000L;
    nanosleep(&ts, NULL);
}

static int i2c_rd(void *c, uint8_t dev7, uint8_t reg, uint8_t *v) { return t210_i2c_read(&((dev *)c)->i2c, dev7, reg, v); }
static int i2c_wr(void *c, uint8_t dev7, uint8_t reg, uint8_t v) { return t210_i2c_write(&((dev *)c)->i2c, dev7, reg, v); }

static void say(void *c, const char *msg, uint32_t v)
{
    dev *d = c;
    printf("%s : 0x%08x\n", msg, v);
    fflush(stdout);
    if (d->log) { fprintf(d->log, "%s : 0x%08x\n", msg, v); fflush(d->log); fsync(fileno(d->log)); }
}

int main(int argc, char **argv)
{
    dev d;
    gm20b_io io;
    const char *logname = getenv("GM20B_LOG");
    int mode = argc > 1 ? gm20b_mode_from_name(argv[1]) : GM20B_MODE_DRY;
    uint32_t boot0;
    gm20b_status st;

    if (mode < 0) { fprintf(stderr, "usage: %s [dry|go|info|falcon|dump|fecs|ring|mmio|survey|soc]\n", argv[0]); return 1; }
    memset(&d, 0, sizeof d);
    d.fd = open("/dev/mem", O_RDWR | O_SYNC);
    if (d.fd < 0) { perror("open /dev/mem (need root, and a kernel that allows it)"); return 2; }
    if (map_all(&d)) return 2;
    d.log = logname ? fopen(logname, "w") : NULL;

    if (!d.log && logname) fprintf(stderr, "warning: cannot open GM20B_LOG=%s\n", logname);

    memset(&io, 0, sizeof io);
    io.ctx       = &d;
    io.read32    = rd32;
    io.write32   = wr32;
    io.i2c_read  = i2c_rd;
    io.i2c_write = i2c_wr;
    io.delay_us  = delay;
    io.log       = say;
    /* no lock needed in user space: nothing else may own I2C5 (see the header comment) */
    t210_i2c_init(&d.i2c, &d, rd32, wr32, delay, NULL, NULL);

    printf("GM20B (%s)\n", gm20b_mode_name(mode));
    /* Ctrl-C, Ctrl-\, Ctrl-Z or a closed terminal must not end or suspend the process while the GPU rail is on. */
    signal(SIGINT, SIG_IGN);
    signal(SIGTERM, SIG_IGN);
    signal(SIGHUP, SIG_IGN);
    signal(SIGPIPE, SIG_IGN);
    signal(SIGQUIT, SIG_IGN);
    signal(SIGTSTP, SIG_IGN);
    st = gm20b_tool_run(&io, mode, &boot0);      /* logs "RESULT: ..." with BOOT_0 itself */

    if (d.log) fclose(d.log);
    close(d.fd);
    return st == GM20B_OK ? 0 : 3;
}

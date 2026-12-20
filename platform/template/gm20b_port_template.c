/* SPDX-License-Identifier: GPL-2.0-only
 * SPDX-FileCopyrightText: 2026 steck0714
 * Author: steck0714 (dumped the GM20B registers and recorded the logs on a real Erista console)
 * PORTING TEMPLATE. Copy to platform/<os>/gm20b_<os>.c and fill in the five places marked "TODO(port)".
 * Everything else (power sequence, I2C5, modes, logging format, restore) is shared and must not be edited here.
 * Read docs/PORTING.md first.
 *
 * Contract with the shared code (include/gm20b.h, platform/tegra_i2c.h):
 *   read32 / write32  physical address, 32 bit, little endian, uncached, in program order, NOT merged or reordered
 *   delay_us          busy-wait or sleep for AT LEAST us microseconds
 *   log               called BEFORE each risky step: the line must be on persistent storage when it returns
 *   lock / unlock     optional: keep other code off I2C5 for one transaction (may be NULL)
 * Build check on any host:  make template      (uses the stub below; it touches no hardware) */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "gm20b_tool.h"
#include "tegra_i2c.h"

/* TODO(port) 1/5: whatever the OS needs to reach physical memory and to log (handles, mapping cache, file). */
typedef struct port {
    int unused;
    t210_i2c i2c;
} port;

#ifdef GM20B_PORT_STUB
/* Host stub so the template compiles and runs without hardware: every read answers 0xffffffff, so a run stops at
 * "WRONG_SOC" without writing anything. Delete this block when porting. */
static int  port_open(port *p) { (void)p; return 0; }
static void port_close(port *p) { (void)p; }
static uint32_t phys_read32(port *p, uint32_t a) { (void)p; (void)a; return 0xffffffffu; }
static void phys_write32(port *p, uint32_t a, uint32_t v) { (void)p; (void)a; (void)v; }
static void sleep_us(port *p, uint32_t us) { (void)p; (void)us; }
static void log_line(port *p, const char *msg, uint32_t v) { (void)p; printf("%s : 0x%08x\n", msg, v); fflush(stdout); }
static void bus_lock(port *p) { (void)p; }
static void bus_unlock(port *p) { (void)p; }
#define HAVE_BUS_LOCK 0
#else
#error "Fill in the TODO(port) functions below, then remove this #error."

/* TODO(port) 2/5: get access to physical memory. Return 0 on success. Mapping is usually page based; map lazily in
 * phys_read32/phys_write32 and cache the pages (see platform/linux/gm20b_linux.c: reg_ptr()). */
static int  port_open(port *p);
static void port_close(port *p);

/* TODO(port) 3/5: the two register accessors. Add a memory barrier after the write if the CPU can reorder. */
static uint32_t phys_read32(port *p, uint32_t phys_addr);
static void     phys_write32(port *p, uint32_t phys_addr, uint32_t value);

/* TODO(port) 4/5: waiting. Must not return early. Called with 1 us .. 5000 us (and from the I2C loops). */
static void sleep_us(port *p, uint32_t us);

/* TODO(port) 5/5: logging and (optionally) the bus lock.
 * log_line: print AND write to a file/serial/debugger, flushed, before returning. A hang must not lose the line.
 * bus_lock / bus_unlock: one I2C transaction at a time; set HAVE_BUS_LOCK to 1 only if you really implement them. */
static void log_line(port *p, const char *msg, uint32_t value);
static void bus_lock(port *p);
static void bus_unlock(port *p);
#define HAVE_BUS_LOCK 0
#endif

/* ---- glue: identical on every OS, do not edit ---------------------------------------------------------------- */
static uint32_t c_rd32(void *c, uint32_t a) { return phys_read32(c, a); }
static void c_wr32(void *c, uint32_t a, uint32_t v) { phys_write32(c, a, v); }
static void c_delay(void *c, uint32_t us) { sleep_us(c, us); }
static void c_log(void *c, const char *m, uint32_t v) { log_line(c, m, v); }
static void c_lock(void *c) { bus_lock(c); }
static void c_unlock(void *c) { bus_unlock(c); }
static int c_i2c_rd(void *c, uint8_t d, uint8_t r, uint8_t *v) { return t210_i2c_read(&((port *)c)->i2c, d, r, v); }
static int c_i2c_wr(void *c, uint8_t d, uint8_t r, uint8_t v) { return t210_i2c_write(&((port *)c)->i2c, d, r, v); }

int main(int argc, char **argv)   /* TODO(port): on OSes without main(), call gm20b_port_run() from your entry point */
{
    port p;
    gm20b_io io;
    uint32_t boot0 = 0;
    gm20b_status st;
    int mode = argc > 1 ? gm20b_mode_from_name(argv[1]) : GM20B_MODE_DRY;   /* default: dry, changes nothing */

    if (mode < 0) { fprintf(stderr, "usage: %s [dry|go|info|falcon|dump|fecs|ring|mmio|survey|soc]\n", argv[0]); return 1; }
    memset(&p, 0, sizeof p);
    if (port_open(&p)) return 2;

    memset(&io, 0, sizeof io);
    io.ctx = &p;
    io.read32 = c_rd32;  io.write32 = c_wr32;
    io.i2c_read = c_i2c_rd;  io.i2c_write = c_i2c_wr;
    io.delay_us = c_delay;  io.log = c_log;
    t210_i2c_init(&p.i2c, &p, c_rd32, c_wr32, c_delay, HAVE_BUS_LOCK ? c_lock : NULL, HAVE_BUS_LOCK ? c_unlock : NULL);

    st = gm20b_tool_run(&io, mode, &boot0);     /* always restores power; logs "RESULT: ..." itself */
    port_close(&p);
    return st == GM20B_OK ? 0 : 3;
}

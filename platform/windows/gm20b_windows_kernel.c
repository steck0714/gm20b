/* SPDX-License-Identifier: GPL-2.0-only
 * SPDX-FileCopyrightText: 2026 steck0714
 * Author: steck0714 (dumped the GM20B registers and recorded the logs on a real Erista console)
 * Windows (ARM64) example of the porting template: the OS-specific parts only, as a WDM-style kernel-mode helper.
 * NOT BUILT OR RUN with the WDK (only a partial MinGW header check). Physical MMIO cannot be reached from user mode on Windows, so a
 * kernel component is required; wire gm20b_win_run() to an IOCTL or to DriverEntry of a test driver.
 * Do NOT run it while Windows' own GPU / I2C drivers own the hardware: boot to a state where they are not loaded. */
#include <ntddk.h>
#include <ntstrsafe.h>
#include "gm20b_tool.h"
#include "tegra_i2c.h"

/* Every window is mapped before anything is written: no mapping (and no mapping failure) while the GPU is powered. */
static const struct { ULONG base, len; int optional; } win[] = {
    { 0x57000000u, 0x01000000u, 0 },   /* GPU BAR0 */
    { 0x60006000u, 0x1000u, 0 },       /* clock and reset */
    { 0x70000000u, 0x1000u, 0 },       /* HIDREV */
    { 0x7000d000u, 0x1000u, 0 },       /* I2C5 */
    { 0x7000e000u, 0x1000u, 0 },       /* PMC */
    /* soc mode (and the MC flush lines of survey). Optional: a window that cannot be mapped reads 0xffffffff. */
    { 0x70019000u, 0x1000u, 1 },       /* memory controller */
    { 0x50000000u, 0x4000u, 1 },       /* Host1x */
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

typedef struct port {
    volatile ULONG *map[NWIN];
    HANDLE log;                 /* log file, opened by gm20b_win_run() */
    KSPIN_LOCK bus;
    KIRQL irql;
    t210_i2c i2c;
} port;

static volatile ULONG *reg_ptr(port *p, ULONG addr)
{
    ULONG i;
    for (i = 0; i < NWIN; i++)
        if (p->map[i] && addr - win[i].base < win[i].len) return p->map[i] + ((addr - win[i].base) >> 2);
    return NULL;
}

static void unmap_all(port *p)
{
    ULONG i;
    for (i = 0; i < NWIN; i++) if (p->map[i]) MmUnmapIoSpace((PVOID)p->map[i], win[i].len);
}

static NTSTATUS map_all(port *p)
{
    ULONG i;
    PHYSICAL_ADDRESS pa;
    for (i = 0; i < NWIN; i++) {
        pa.QuadPart = win[i].base;
        p->map[i] = (volatile ULONG *)MmMapIoSpaceEx(pa, win[i].len, PAGE_READWRITE | PAGE_NOCACHE);
        if (!p->map[i] && !win[i].optional) { unmap_all(p); return STATUS_INSUFFICIENT_RESOURCES; }
    }
    return STATUS_SUCCESS;
}

static uint32_t c_rd32(void *c, uint32_t a) { volatile ULONG *r = reg_ptr(c, a); return r ? READ_REGISTER_ULONG((PULONG)r) : 0xffffffffu; }
static void c_wr32(void *c, uint32_t a, uint32_t v) { volatile ULONG *r = reg_ptr(c, a); if (r) WRITE_REGISTER_ULONG((PULONG)r, v); KeMemoryBarrier(); }

static void c_delay(void *c, uint32_t us)
{
    (void)c;
    if (us >= 1000) {                                       /* long waits: let the scheduler run (PASSIVE_LEVEL) */
        LARGE_INTEGER t; t.QuadPart = -(LONGLONG)us * 10;   /* 100 ns units, relative */
        KeDelayExecutionThread(KernelMode, FALSE, &t);
    } else {
        while (us) { ULONG n = us > 50 ? 50 : us; KeStallExecutionProcessor(n); us -= n; }   /* max 50 us per call */
    }
}

static void c_log(void *c, const char *m, uint32_t v)
{
    port *p = c; char line[200]; IO_STATUS_BLOCK iosb; size_t n = 0;
    if (!NT_SUCCESS(RtlStringCbPrintfA(line, sizeof line, "%s : 0x%08x\r\n", m, v))) return;
    DbgPrint("GM20B %s", line);
    if (p->log && NT_SUCCESS(RtlStringCbLengthA(line, sizeof line, &n)))
        ZwWriteFile(p->log, NULL, NULL, NULL, &iosb, line, (ULONG)n, NULL, NULL);   /* synchronous: on disk before return */
}

/* One I2C transaction at a time, interrupts of lower priority held off. Keep this short: it is only used by tegra_i2c.c. */
static void c_lock(void *c) { port *p = c; KeAcquireSpinLock(&p->bus, &p->irql); }
static void c_unlock(void *c) { port *p = c; KeReleaseSpinLock(&p->bus, p->irql); }

static int c_i2c_rd(void *c, uint8_t d, uint8_t r, uint8_t *v) { return t210_i2c_read(&((port *)c)->i2c, d, r, v); }
static int c_i2c_wr(void *c, uint8_t d, uint8_t r, uint8_t v) { return t210_i2c_write(&((port *)c)->i2c, d, r, v); }

/* Default log file, used when the caller passes no path. \SystemRoot follows the Windows volume, whatever its letter.
 * It can also be replaced at build time with /DGM20B_DEFAULT_LOG=L"...". */
#ifndef GM20B_DEFAULT_LOG
#define GM20B_DEFAULT_LOG L"\\SystemRoot\\GM20B.txt"
#endif

/* log_path: NT path of the log file, or NULL for GM20B_DEFAULT_LOG. Examples:
 *   L"\\??\\D:\\GM20B.txt"                       a drive letter
 *   L"\\Device\\HarddiskVolume3\\GM20B.txt"        a volume that has no drive letter
 * If the file cannot be opened the run continues and logs with DbgPrint only.
 * Call at PASSIVE_LEVEL. mode: GM20B_MODE_*. Returns the shared status; the tool restores power itself. */
NTSTATUS gm20b_win_run(int mode, PCWSTR log_path, gm20b_status *status_out, uint32_t *boot0_out)
{
    static port p;                                          /* large and used once: not on the kernel stack */
    gm20b_io io;
    UNICODE_STRING name;
    OBJECT_ATTRIBUTES oa;
    IO_STATUS_BLOCK iosb;
    NTSTATUS ns;

    /* before the log file is truncated: a bad mode must not destroy the log of the previous run */
    if (mode < GM20B_MODE_DRY || mode > GM20B_MODE_SOC) return STATUS_INVALID_PARAMETER;

    RtlZeroMemory(&p, sizeof p);
    KeInitializeSpinLock(&p.bus);
    RtlInitUnicodeString(&name, (log_path && log_path[0]) ? log_path : GM20B_DEFAULT_LOG);
    InitializeObjectAttributes(&oa, &name, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);
    ns = map_all(&p);
    if (!NT_SUCCESS(ns)) return ns;
    if (!NT_SUCCESS(ZwCreateFile(&p.log, FILE_APPEND_DATA | SYNCHRONIZE, &oa, &iosb, NULL, FILE_ATTRIBUTE_NORMAL, 0,
                                 FILE_OVERWRITE_IF, FILE_SYNCHRONOUS_IO_NONALERT | FILE_WRITE_THROUGH, NULL, 0)))
        p.log = NULL;                                       /* DbgPrint only */

    RtlZeroMemory(&io, sizeof io);
    io.ctx = &p;  io.read32 = c_rd32;  io.write32 = c_wr32;
    io.i2c_read = c_i2c_rd;  io.i2c_write = c_i2c_wr;  io.delay_us = c_delay;  io.log = c_log;
    t210_i2c_init(&p.i2c, &p, c_rd32, c_wr32, c_delay, c_lock, c_unlock);

    *status_out = gm20b_tool_run(&io, mode, boot0_out);

    unmap_all(&p);
    if (p.log) ZwClose(p.log);
    return STATUS_SUCCESS;
}

# Status

The evidence is the GpuPing 0.7 / 0.8 hardware log of **one Erista console, two runs per mode: GpuPing 0.7 on 2026-12-13 and GpuPing 0.8 on 2026-12-19**.
The two runs agree on every value recorded here (see below), so the results repeat on that unit. Unit-to-unit variation is
not known yet.
The GpuPing **0.9** logs of all nine modes, including the first `mmio` and `survey` runs, are kept in this repository:
[`logs/20261219-erista-0.9/`](../logs/20261219-erista-0.9) (recorded 2026-12-19). The first seven agree with the values this repository took
from the 0.7 / 0.8 logs (power steps, `BOOT_0`, `PMC_ENABLE`, PTOP, Falcon `CAPS`, the ping result, the restore stage). The 0.7 logs are published:
[W4T-Windows-Drivers, `clean/gpuping/logs/20261213-erista`](https://github.com/steck0714/W4T-Windows-Drivers/tree/winx-test/clean/gpuping/logs/20261213-erista).

## Confirmed (Erista, one console)

- After power-on, `BOOT_0 = 0x12B000A1` (GM20B).
- `PMC_ENABLE = 0xC0012020`. PTOP (the engine list) is readable.
- Our own program runs on the PMU Falcon (`D[4] = D[0] + 0x57344321`).
- After PRIV ring init (`gm20b_privring_init`), our program runs on both FECS and GPCCS.
  Before ring init, every GPCCS register reads `0xBADF3000`.
- In every mode the power state was restored (confirmed by reading the registers back; not an external measurement).

Also visible in those logs, and easy to trip over:

- `CLK_ENB_X = 0x23020780` before power-on: both GPU clock bits are already set, and the restore leaves them set.
- `UC_CTRL = 0x00000010` (stopped) on PMU, FECS and GPCCS **before** our program is started. "Stopped" alone does not
  show that a program ran; the self-test checks `D[4]`.
- Unimplemented offsets in the PMC range read `0xBAD00200`, not `0xBADFxxxx`. Both are error reads. (GpuPing 0.7 **and
  0.8** only recognised the second form, so their logs count 0 errors for the PMC block although 206 of the printed
  PMC lines are `0xBAD00200`. This library counts both.)
- Error counts in the 0.8 `dump` log, for comparison: PMU 342 (first error value `0xBADF5040`), FECS 223 (`0xBADF1200`),
  GPCCS 223 (`0xBADF3000`). 223 = 256 reads - 33 skipped (+0x64 and +0x180..+0x1ff), so FECS and GPCCS return an error
  for every register that is read while their engines are disabled.
- After `gm20b_privring_init`: `0x120058` reads `0x00000000` and `PMC_ENABLE` is back to `0xC0012020` (the ring bit is
  pulsed, not left changed).

| Falcon | CAPS | IMEM | DMEM |
|---|---|---|---|
| PMU | `0x400CC060` | 24 KiB | 24 KiB |
| FECS | `0x20202060` | 24 KiB | 4 KiB |
| GPCCS | `0x20101838` | 14 KiB | 3 KiB |

## `mmio` and `survey` (GpuPing 0.9, 2026-12-19, `logs/20261219-erista-0.9/`)

`mmio`: FECS ran 13 entries and GPCCS 6, every one finished, and the program's own CAPS read through `I[]` matched the host's.
- **GR registers can be read and written from our own Falcon program.** The CC_SCRATCH registers (`0x409800`, `0x502800`,
  `0x41a800`) read back what was written, both from the Falcon and from the host. `0x409604`, `0x502608`, `0x400100`, `0x400500` agree with the host.
- **Outside graphics, the Falcon gets an error.** BOOT_0 (`0x000000`), PMC_ENABLE (`0x000200`) and PTIMER (`0x009400` / `0x009410`)
  read `0xBADF1100` from inside FECS and GPCCS, while the host reads them normally. The library marks those lines
  `(error value: not reachable from this Falcon)`. `MMIO_CTRL` does not tell the two cases apart (`0x08...` either way).
- `0x41a800` (GPCCS broadcast address) and `0x502800` (GPC0) are the same register: a write through one is seen through the other.
- `0x400700` reads `0x00400081` in the Falcon and `0x00400000` on the host: a status register, probably busy while the Falcon runs (not checked).

`survey` (read only; `PMC_ENABLE` was `0xC0012020` again afterwards, no hang):
- PTIMER counts (`TIME_0` delta `0x9A840` over a 1 ms wait). `0x120058 = 0`. The clamp is off.
- Readable: PRI ring, parts of PBUS / LTC / PFUSE, PTHERM, PCLOCK / PLL, PGRAPH, GPC broadcast / GPC0, and many registers of GPC0 TPC0.
- Not readable: PFB / MC, copy engine 0 and FBPA (`0xBADF1100` for the whole block), PFIFO / PBDMA with the engine disabled (`0xBAD0DA00`).
  PFIFO enabled: some registers read (`0x2004`, `0x2250`, ...), most still `0xBAD00200`. PRAMIN: all `0xFFFFFFFF`.
- 0.9 also read `0xBAD0DA00` and `0xBAD00200` as error values; both are handled by `gm20b_dump_block`.

## 0.9.1 / 0.9.2 (2026-12-20, `logs/20261220-erista-0.9.2/`, `logs/20261220-erista-0.9.1-soc-froze/`)

Same console. Everything GpuPing ran is in the `W4T-Windows-Drivers` repository; this library only follows it. Not run from this library on a console.
- `mmio` with the extra entries (FECS 16, GPCCS 9, all finished): `0x400080`, `0x400088`, `0x504038` (FECS) and `0x500380`, `0x504038`, `0x400080` (GPCCS) read the same through the Falcon as on the host.
- `survey` with the extra blocks, no hang: PBDMA is readable once PFIFO is enabled (values look random, reproducibility not checked), the PFB MMU part
  (`0x100c00`) is readable although `0x100000`-`0x1003ff` are all errors, GPC0 TPC1 reads the same as TPC0, PGRAPH continues readable.
  PTIMER delta: 633,920 per 1 ms, 6,153,376 per 10 ms, 61,432,032 per 100 ms. About 614 MHz (19.2 MHz x 32 = 614.4 MHz fits; a guess), **not 1 ns per tick**.
- New mode `soc` (read only, the GPU is not powered): PMC power gates `0x3FFEC14D` (display, SOR, VIC, NVDEC, NVJPG, VENC on; 3D off). Display controller A (512 bytes) and DSI (256 bytes) read fine
  with one register logged before each read; both need power + clock + reset released. **Host1x froze the console in 0.9.1** when scanned from its base (somewhere in `+0x8`..`+0xff`):
  the power / clock / reset check passing does not make a unit safe to scan. 0.9.2 logs its state only and finished.
- 0.9.3 additions (display B, DSI-B, VIC, NVDEC, NVJPG, SOR0/1, nine single Host1x sync registers, more survey blocks) are in this library but **have not run on any console**.
  Partition numbers are unchecked; the CAR bits match Linux's reset numbers. The last `soc: reading` line names a hang.

## Cause of the PRAMIN test failures (2026-12-25, GpuPing 0.9.6 / 0.9.6c)

**The failures reported in the sections below were a bug in GpuPing, not a limit of the GPU or memory.** MdePkg's AArch64
`BaseCacheMaintenanceLib` functions are `ASSERT (FALSE)` stubs, so a RELEASE build never wrote the test page back from the
CPU cache. With `dc civac` added (0.9.6c, a binary patch), one `pramin` run covering 10 pages (2 GiB to above 5 GiB) passed
16/16 on every page in both directions with no MC error; unpatched 0.9.6 had failed on pages 1, 2 and 6. GpuPing 0.9.7
has the fix in source (host test and QEMU pass, **not run on a console**). This library does not use that EDK2 library.
Logs: `W4T-Windows-Drivers` `clean/gpuping/logs/20261225-erista-v096*/`.

## 0.9.3 (2026-12-25, `logs/20261225-erista-0.9.3/`)

Same console; this is GpuPing's result, and this library only follows it (not run from here). All modes finished except `soc`.
- **`soc` froze on SOR0**: it passed power / clock / reset (`0x110`) and the console froze on its first register `0x54540000`. Host1x was the first such case. Display B, DSI-B, VIC, NVDEC and NVJPG were skipped by the gate (clock off or reset held). SOR0 / SOR1 are now state only; the Host1x single reads have still not run.
- PTIMER runs at **614.4 MHz** (measured against the 19.2 MHz ARM timer, three 1 s runs), not 1 ns per tick.
- Copy engine 2 (PTOP, PMC_ENABLE bit 21): the bit sticks but all of `0x106000..` reads `0xBADF5040`. The CE0 / CE1 bits (6 / 7) do not stick at all.
- The other Falcon probes (`0x084000`..`0x087000`, `0x840000`: `0xBADF1100`; `0x110000`: `0xBAD00100`) answer nothing (the engines were not enabled).
- GpuPing's PRAMIN window test (BAR0_WINDOW to a sysmem page) read `0xAFAFAFAF`, 0 of 16 words matching our page, so it wrote nothing. **In another run it passed** (next section). Not ported: `gm20b_io` has no test-page or ARM-timer hook.
- mmio, 20 + 13 entries: the Falcon sees the same as the host for `0x405000` (errors) / `0x410000` / `0x501000` / `0x503000`.

## 0.9.3, another run: PRAMIN reads and writes RAM (2026-12-25, `logs/20261225-erista-0.9.3-b/`)

Same console and GpuPing version, a separate run (which of the two came first is not known). With no firmware loaded by GpuPing,
the GPU **read and wrote system RAM** through the PRAMIN window: 16 of 16 words read matched the page, 16 words written at
`+0x1000` read back through the GPU, and the CPU saw all 16.

| Run | `BAR0_WINDOW` (RAM page) | Read | Write |
|---|---|---|---|
| `...-0.9.3` | `0x03016E4E` (`0x16E4E0000`) | 0/16, all `0xAFAFAFAF` | not tried |
| `...-0.9.3-b` | `0x03016E32` (`0x16E320000`) | 16/16 | 16/16 |

So the path CPU -> PRAMIN -> memory controller -> DRAM can work, but it had worked in one of two runs at this point (cause found later: the cache bug above).
It says nothing about the framebuffer target, the copy engines, GPU virtual memory or Falcon DMA.

## Memory controller: the GPU's reads arrive there (re-read of the logs, 2026-12-25)

The `soc` logs of 0.9.1 to 0.9.3 all have `MC 0x000 = 0x40`, `0x008 = 0x20000058`, `0x00c = 0`. By Linux's `drivers/memory/tegra` tables: EMEM decode error, **read by client 88 = `gpusrd`**,
address 0. So GPU reads do reach the memory controller; this one aimed at an address that is not DRAM. When it was latched is not known.
GpuPing 0.9.5 (in `W4T-Windows-Drivers`) has a mode `mc` to find out: it clears the record, reads RAM through the PRAMIN window and logs the MC error registers after each try. It has now run (next section); this library does not have it.

## 0.9.5 (2026-12-25, `logs/20261225-erista-0.9.5/`)

GpuPing's result; this library only follows it. All 11 modes finished. `mc` reads 4 words through the PRAMIN window per target and
clears `MC_INTSTATUS` before each (no writes through the window):

| Target | `BAR0_WINDOW` | Read | `MC_INTSTATUS` after |
|---|---|---|---|
| vidmem address 0 | `0x00000000` | all `0xFFFFFFFF` | `0x40` (EMEM decode error, `gpusrd`, address 0) |
| RAM page above 4 GiB, non-coherent | `0x03016E4E` | 0/4, `0xAFAFAFAF` | 0 |
| RAM page below 4 GiB, non-coherent | `0x0300FDFA` | 4/4 | 0 |
| RAM page below 4 GiB, coherent | `0x0200FDFA` | 4/4 | 0 |

- Reading vidmem address 0 raises the same error that earlier `soc` logs found latched, so a PRAMIN read with the window at 0 is a likely source of it.
- The page at `0x16E4E0000` has now failed three times (0.9.3 `survey`, 0.9.5 `survey` and `mc`), without an MC error.
  `0x16E320000` (0.9.3-b) and `0xFDFA0000` worked. So the failure follows the address in the runs so far; being above 4 GiB alone does not explain it (cause found later: the cache bug above).
- `soc` finished for the first time with SOR0 / SOR1 / Host1x as state only; the nine single Host1x sync reads all returned.

## 0.9.10 (2026-12-26, `logs/20261226-erista-0.9.10/`)

Same console; GpuPing's result, not run from this library. All 14 modes finished.
- `pramin`: 8 pages below and above 4 GiB, 16/16 both directions, MC INTSTATUS 0.
- `pmu` (first run): untouched PMU has FBIF `TRANSCFG0..7` = `CTL` = `0x110`; DMA requires an instance block, physical addresses are not allowed.
- `nv` (first run): with CE2 enabled, `0x106904` reads `0x00000007` and `0x106908` / `0x106F14` read `0`, although `0x106000..0x1063ff` all read
  `0xBADF5040` in `survey`. So not all of CE2 is unreachable. No copy has been tried.

## Not confirmed

- Whether 3D works. The only code that ran is a 20-byte program that adds and halts.
- Whether non-secure code can touch the protected registers that context switching needs.
  Linux nouveau starts the GM20B FECS with signed firmware (ACR).
- Anything that needs the framebuffer / memory controller: PFB / MC, the copy engine and FBPA read `0xBADF1100` in the
  `survey`, and the PRAMIN window reads `0xFFFFFFFF` while `BAR0_WINDOW` is 0 (vidmem). System RAM through the window worked
  in the cache-fixed run (above); the copy engine, GPU virtual memory and Falcon DMA are untried.
- Context switching and 3D. FECS / GPCCS can reach the GR registers (below), but nothing was run beyond reads and the scratch registers.
- Loading code larger than one 256-byte page. `gm20b_falcon_exec` supports it, but only one page was tried on hardware.
- **Mariko** (revised Switch, Switch Lite, OLED). The power rail is probably different, and `gm20b_power_probe` only
  lets the measured Erista rail through. Not tested; do not try it.
- Several consoles (two runs on one console agree).

## Mode results from the Erista log

| Mode | Result |
|---|---|
| `dry` | CHECKS_PASSED (the library logs it the same way and returns `GM20B_OK`) |
| `go` | OK |
| `info` | OK |
| `falcon` | OK |
| `dump` | OK (FECS / GPCCS read `0xBADFxxxx` because those engines stay disabled there; 0.8 log) |
| `fecs` | FALCON_DID_NOT_RUN (FECS ran, GPCCS unreachable without the ring: expected) |
| `ring` | OK (both FECS and GPCCS ran) |
| `mmio` | OK (0.9.3 log: 20 + 13 entries, see above) |
| `survey` | OK (0.9.3 log: read only, nothing hung) |
| `soc` | Display A / DSI read fine (0.9.2). **SOR0 froze the console in 0.9.3** (now state only); Host1x single reads not run |

## Next steps (candidates)

1. On a real Erista, run `gm20b_power_probe` → `gm20b_power_on` → `gm20b_power_off` and check that the result matches GpuPing.
2. ~~Run `mmio`~~ Done: the GR registers are reachable. Next: what the Falcon can write beyond CC_SCRATCH (still only the scratch registers were written).
3. Find out how the memory side (PFB / MC / FBPA) is brought up. Without it nothing in the GPU can use memory.
4. Consider our own context switching, now that FECS / GPCCS are known to reach the GR registers.

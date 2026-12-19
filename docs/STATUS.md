# Status

The evidence is the GpuPing 0.7 / 0.8 hardware log of **one Erista console, two runs per mode: GpuPing 0.7 on 2026-12-13 and GpuPing 0.8 on 2026-12-19**.
The two runs agree on every value recorded here (see below), so the results repeat on that unit. Unit-to-unit variation is
not known yet.
The GpuPing **0.8** logs of the seven modes up to `ring` are kept in this repository:
[`logs/20261219-erista-0.8/`](../logs/20261219-erista-0.8) (recorded 2026-12-19). They agree with the values this repository took from the 0.7 logs
(power steps, `BOOT_0`, `PMC_ENABLE`, PTOP, Falcon `CAPS`, the ping result, the restore stage). The 0.7 logs are published:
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

## Not confirmed

- Whether 3D works. The only code that ran is a 20-byte program that adds and halts.
- Whether non-secure code can touch the protected registers that context switching needs.
  Linux nouveau starts the GM20B FECS with signed firmware (ACR).
- Whether our FECS / GPCCS programs can read and write internal GR registers. This is the `mmio` mode: it is
  implemented in `tools/gm20b_mmio.c`, but no result has been recorded yet.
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
| `mmio` | not run yet |

## Next steps (candidates)

1. On a real Erista, run `gm20b_power_probe` → `gm20b_power_on` → `gm20b_power_off` and check that the result matches GpuPing.
2. Run `mmio` and record, register by register, which are readable and which are refused.
3. If they are readable, consider our own context switching. If they are refused, 3D without firmware stops there.

# GM20B — Tegra X1 (Erista) GPU bring-up library

> **Erista only.** This project targets the **Erista** variant of the Nintendo Switch: the original console with the
> **Tegra X1 (Tegra210, "T210")** SoC and its **GM20B** GPU. The power sequence is written for, and was measured on,
> the Erista GPU rail (MAX77621 on I2C5, enabled by MAX77620 GPIO6). **Mariko** units (the revised Switch, Switch
> Lite, Switch OLED; Tegra210B01) have not been tried and are expected to use different regulators. The code refuses to
> continue when the SoC ID is not T210 (the revision check documented in `t210_power.c` is meant to reject Mariko's T210B01)
> or when the regulator does not look like the measured Erista one. That is a safety net that has not been tried on a
> Mariko console, not a guarantee: do not run it on Mariko hardware.

This is a restructuring of steck0714's [GpuPing](https://github.com/steck0714/W4T-Windows-Drivers/tree/winx-test/clean/gpuping)
(branch `winx-test`, `clean/gpuping`), which is where the hardware results come from.

A small C library and a set of command-line tools that power the GM20B GPU, read its identity and engine list, and run
**our own code** on its Falcon microcontrollers (PMU, FECS, GPCCS), but only for what has been **verified on real
hardware**. It does not depend on any OS or on UEFI: the caller supplies four things (register access, I2C, delay,
log). No firmware blobs are included.

The code was written by an AI (Claude) from public documentation and from sequences that ran on one console. Read the
safety notes before running it.

## Safety notes

- The power tool writes to the PMIC (regulator voltage, GPIO), clocks and resets. A bug or a different board revision
  can leave the console in a bad power state. `gm20b_power_off` puts every value back and reads it back, but that is a
  read-back, not an external measurement. If it reports `RESTORE_FAILED`, **power the console off**.
- Run `dry` first. It only reads and checks; it changes nothing.
- Do not run it while another driver (Windows or Linux GPU / I2C drivers, nouveau, nvgpu) owns the GPU or I2C5.
- Use at your own risk. No warranty (see the licences).

## Licences (read this first)

| Location | Licence | Why |
|---|---|---|
| `include/`, `src/`, `asm/` | MIT (`LICENSE`, notices in `THIRD-PARTY.txt`) | Own code; references are MIT-style only |
| `power/` (Erista power-on) | **GPL-2.0-only** (`power/COPYING`) | The sequence follows GPL-2.0 code |
| `tools/`, `platform/` | GPL-2.0-only | They link `power/` |
| `tests/` | GPL-2.0-only | They link `power/` |

The MIT part works without `power/` (you then power the GPU yourself). Any executable that uses `power/` is GPL-2.0.
Details and sources: [docs/LICENSING.md](docs/LICENSING.md), [docs/PROVENANCE.md](docs/PROVENANCE.md).

## What works (verified on one Erista console)

| Feature | Function | Where |
|---|---|---|
| Pre-flight checks (changes nothing) | `gm20b_power_probe` | `power/` (GPL) |
| Power on and read BOOT_0 | `gm20b_power_on` | `power/` (GPL) |
| Put power state back (retryable on failure) | `gm20b_power_off` | `power/` (GPL) |
| Read the engine list (PTOP) | `gm20b_read_ptop` | `src/` (MIT) |
| PRIV ring init (needed to reach GPCCS) | `gm20b_privring_init` | `src/` (MIT) |
| Probe a Falcon / run our own code on it | `gm20b_falcon_probe`, `gm20b_falcon_exec` | `src/` (MIT) |
| 20-byte ping program on a Falcon | `gm20b_falcon_selftest` | `src/` (MIT) |
| Register dump helper | `gm20b_dump_block` | `src/` (MIT) |
| Falcon MMIO window access (`mmio` mode) | `gm20b_falcon_mmio` | `tools/` (GPL) |
| Read-only register survey (`survey` mode) | `gm20b_tool_run` | `tools/` (GPL) |

## What does not work yet (not verified)

3D, context switching, signed firmware (ACR), display, Mariko (Switch Lite / OLED / revised Switch). Our own Falcon programs
reach the GR registers (`mmio`), but the memory side (PFB / MC / FBPA) cannot be read yet (`survey`). See [docs/STATUS.md](docs/STATUS.md).

## Run modes

Each mode includes the one before it, so a refusal or a hang shows exactly how far things got.

| Mode | What it does |
|---|---|
| `dry` (default) | checks only; changes nothing |
| `go` | power on, read BOOT_0, power off |
| `info` | `go` + read-only inventory (PMC_ENABLE, PTOP) |
| `falcon` | `info` + our program on the PMU Falcon |
| `dump` | `falcon` + log registers of PMC / PMU / FECS / GPCCS (never code memory) |
| `fecs` | `info` + our program on FECS and GPCCS (GPCCS is expected NOT to answer without the ring) |
| `ring` | `info` + ring init, then as `fecs`: both answer |
| `mmio` | `info` + ring init, then FECS / GPCCS reach GPU registers through the Falcon MMIO window |
| `survey` | `info` + ring init, then a read-only scan of the GPU register blocks; `PMC_ENABLE` is put back |
| `soc` | read only: PMC power gates, CAR clocks / resets, memory controller, display A/B, DSI, VIC, NVDEC, NVJPG, SOR, a few Host1x registers. **The GPU is not powered.** Only the display A / DSI part has run on a console |

The log is written **before** each risky step, so if the console hangs, the last line names the step.

## Library usage

```c
#include "gm20b.h"
#include "gm20b_power.h"          /* GPL-2.0-only module. Omit it and power the GPU yourself to stay MIT. */

gm20b_io io = { ctx, read32, write32, i2c_read, i2c_write, delay_us, log };
gm20b_saved saved;
uint32_t boot0;

if (gm20b_power_on(&io, &saved, &boot0) == GM20B_OK && gm20b_boot0_is_gm20b(boot0)) {
    gm20b_privring_init(&io);
    gm20b_falcon_selftest(&io, GM20B_FALCON_PMU, GM20B_PMC_ENABLE_PMU);
    gm20b_power_off(&io, &saved);
}
```

## Repository layout

| Path | Contents |
|---|---|
| `include/` | public API (`gm20b.h`) and verified register map (`gm20b_regs.h`) |
| `src/` | MIT core: GPU access, PRIV ring, Falcon, self-test, register dump |
| `power/` | GPL-2.0-only Erista power-on / power-off |
| `tools/` | shared run modes (`gm20b_tool.*`), Falcon MMIO test (`gm20b_mmio.c`, `falcon_mmio.asm`) |
| `platform/` | Tegra210 I2C5 driver (`tegra_i2c.*`) and the front ends: `linux/`, `uefi/` (EDK II), `windows/` (kernel-mode example), `template/` (start here to port) |
| `asm/` | Falcon test program source (`falcon_ping.asm`) |
| `tests/` | host-side test with a fake Tegra210 / GM20B |
| `docs/` | status, licensing, provenance, porting guide |
| `logs/` | GpuPing 0.9 hardware logs of all nine modes (one Erista console, 2026-12-19) |

## Build and test (host, no hardware)

```
make core       # MIT part only; proves it does not need power/
make test       # everything, against a fake Tegra210; runs the sequencing / rollback / restore tests
make linux      # builds build/gm20b_linux (needs root and /dev/mem to RUN)
make template   # builds the porting template with its hardware-free stub
```

The fake hardware checks our sequencing logic only. It proves nothing about real hardware. On a real console, start
with `dry`.

```
make linux CC=aarch64-linux-gnu-gcc   # cross-build the Linux tool for arm64 (run `make clean` first)
tools/build-uefi.sh path/to/edk2      # build/GM20B.efi (AArch64 UEFI)
```

GitHub Actions (`.github/workflows/build.yml`) runs these builds when this folder is the repository root.

| Front end | Built | Run on a console |
|---|---|---|
| Linux (`/dev/mem`) | yes (x86-64 host, arm64 cross) | no |
| UEFI | yes (EDK II, GCC); QEMU stops at `WRONG_SOC` | no |
| Windows kernel | no (needs the WDK; no `DriverEntry`) | no |
| Template | yes (hardware-free stub) | no |

## Porting to another OS

Copy `platform/template/gm20b_port_template.c`, fill in five small functions, follow [docs/PORTING.md](docs/PORTING.md).

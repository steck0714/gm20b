# Porting to another OS

The shared code (`include/`, `src/`, `power/`, `tools/`, `platform/tegra_i2c.*`) never calls the OS. Per OS you write
only **physical register access, waiting, logging and (optionally) a bus lock**: four or five small functions.
The template is `platform/template/gm20b_port_template.c`; fill in the five `TODO(port)` places.

Everything here is for the **Erista** (Tegra X1 / T210) Switch. A port to another OS does not make other hardware work.

## Contract (what the shared code requires from your functions)

| Function | Requirement |
|---|---|
| `read32` / `write32` | Physical address, 32 bit, little endian, uncached. Never reordered, never merged. Barrier after a write. |
| `delay_us` | Must **not return early**. Called with 1 us to 5000 us. |
| `log` | Called **before** each risky step. When it returns, the line must be on a file or serial port, so that a hang does not lose it. |
| `lock` / `unlock` | Optional. Keep other code off I2C5 for one transaction. Pass `NULL` if you cannot. |

## Steps

1. Copy the template to `platform/<os>/gm20b_<os>.c`. Delete the `#ifdef GM20B_PORT_STUB` block and the `#error`, then
   implement the five places.
2. Run `make template` to check that the template builds on a host (it touches no hardware).
3. **Always start with `dry`.** It changes nothing. If it stops with `WRONG_SOC`, `GPU_NOT_IDLE` or `PMIC_MISMATCH`,
   that is an environment problem, not a porting bug (another driver owns the GPU or I2C5, or the board is not an Erista).
4. Then go one step at a time: `go` → `info` → `falcon` → `dump` → `fecs` → `ring` → `mmio` → `survey`. `soc` is separate (reads only, GPU not powered); map the SoC windows listed in the Linux / Windows ports first, and treat an unmappable window as 0xffffffff reads. Each mode includes the one
   before, so where it stops is where the problem is.
5. Always keep the log. If there is no `RESULT:` line, the line before it is the step that hung.

## OS pitfalls

| OS | Note |
|---|---|
| Linux | Needs `/dev/mem` (turn off `CONFIG_STRICT_DEVMEM` or boot with `iomem=relaxed`). Do not load nvgpu / nouveau / the I2C driver. |
| UEFI | Raise to `TPL_NOTIFY` for one I2C transaction only. Do the log file writes at a low TPL. |
| Windows | User mode cannot touch physical MMIO; you need a kernel driver (example in `platform/windows/`, not built with the WDK). `KeStallExecutionProcessor` takes at most 50 us per call. Do not run while Windows' own GPU / I2C drivers own the hardware. |
| Others (RTOS, bare metal) | If physical addresses are directly accessible, `read32` can be `*(volatile uint32_t *)a`. `delay_us` may be a calibrated loop. |

## What not to change in a port

The power-on order, the `probe` checks and the restore (`power/`, `tools/`) must not be modified per OS. If you want
to change them, change the shared code so that every OS behaves the same.

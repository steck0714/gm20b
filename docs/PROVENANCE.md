# Provenance

## Origin

This library is a restructuring of **GpuPing**, by steck0714: https://github.com/steck0714/W4T-Windows-Drivers
(branch `winx-test`, directory `clean/gpuping`, GPL-2.0-only). The hardware results (Erista console; GpuPing 0.7 logs 2026-12-13, 0.8 logs 2026-12-19),
the values and the steps all come from there. GpuPing's own provenance notes are `clean/PROVENANCE-ja.md` in that repository.
The sequence in GpuPing was matched against `drivers/t210-icosa/drivers/TegraGpu/platform/t210_power.c` (branch `test`
of the same repository).

The code was written by the AI Claude. It is a restructuring of GpuPing, not an independent rewrite: several parts are
carried over from `clean/gpuping` with the same logic, and some data is identical byte for byte (checked on 2026-12-17
against commit `ba87bde` of `winx-test`): the 20-byte ping program and the 108-byte `falcon_mmio` program, every
register address / bit / value of the power sequence, the Falcon offsets, the two MMIO register lists, the I2C transfer
logic of `tegra_i2c.c`, and `dump_block` (now `src/dump.c`). The git history of `clean/gpuping` shows only steck0714 and
Claude as authors. The MIT files in `include/`, `src/` and `asm/` therefore reuse the owner's own GpuPing code (which is
GPL-2.0-only there); relicensing it as MIT is the copyright holder's choice, see LICENSING.md.
What to write (register numbers, bits, values, sequences) is based on the sources below. The licence research and
decisions are in [LICENSING.md](LICENSING.md).

| Content | Source | Treatment |
|---|---|---|
| Power-on / restore sequence (`power/power_erista.c`) | The values and steps that GpuPing (`clean/gpuping` in `W4T-Windows-Drivers`, GPL-2.0-only) ran on an Erista console. GpuPing follows `t210_power.c` (GPL-2.0-only) | Order and structure match GPL code, so **all of `power/` is GPL-2.0-only** |
| Falcon MMIO test (`tools/gm20b_mmio.c`, `tools/falcon_mmio.asm`) | GpuPing 0.8 (GPL-2.0-only), MMIO window as used by nouveau `gr/fuc/com.fuc` | GPL-2.0-only; kept out of the MIT directories |
| Tegra210 I2C5 transfers (`platform/tegra_i2c.c`) | GpuPing's UEFI front end (GPL-2.0-only), which follows hekate `bdk/soc/i2c.c` | GPL-2.0-only |
| PRIV ring init (`src/privring.c`) | Linux nouveau `privring/gk20a.c` (MIT-style, Copyright (c) 2014 NVIDIA CORPORATION) | Sequence re-expressed; notice in THIRD-PARTY.txt |
| Falcon load / start (`src/falcon.c`) | Linux nouveau `falcon/v1.c` (MIT-style, Copyright (c) 2016 NVIDIA CORPORATION) | Sequence re-expressed; notice in THIRD-PARTY.txt |
| Falcon register layout (`include/gm20b_regs.h`) | envytools rnndb / documentation (MIT-style), nouveau | Public register meanings; code is our own |
| Engine list location (0x22700, 64 words) | nouveau `top/gk104.c` (MIT-style, Red Hat) | Only the address fact was used |
| Falcon registers, ports, PMC_ENABLE bits (`gm20b_regs.h`) | envytools `rnndb/falcon.xml`, `rnndb/bus/pmc.xml` and `docs/hw/falcon` | Public register descriptions; read, not copied |
| Falcon load / start (`falcon.c`), also checked against | nouveau `falcon/gm200.c` (Red Hat, MIT-style); GpuPing's notes say it and `falcon/v1.c` were read, no code was copied | Behaviour matched only |
| Falcon MMIO window use (`tools/falcon_mmio.asm`) | nouveau `gr/fuc/com.fuc` and `macros.fuc` (Red Hat, MIT-style), per GpuPing's notes: read, no code copied | Register offsets only; the program is our own |
| Ping program (`asm/falcon_ping.asm`) | Own work, assembled with envyas | |

## Policy

- No NVIDIA / Nintendo firmware and no files dumped from a console (excluded by `.gitignore`).
- No GPL code is imported into the MIT part. Everything that uses a GPL-derived sequence lives in GPL directories.
- Nothing that was not verified on hardware is described as verified: see the `[HW]` / `[REF]` marks in
  `include/gm20b_regs.h` and [STATUS.md](STATUS.md).

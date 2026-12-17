# Licensing notes

Researched 2026-12-17. This is not legal advice; ask a professional before you publish or distribute.

## Conclusion

| Location | Licence | Reason |
|---|---|---|
| `include/`, `src/`, `asm/` | MIT | Own code; references are MIT-style only (table below). Notices in `THIRD-PARTY.txt` |
| `power/` | **GPL-2.0-only** | The power-on order and values follow GPL-2.0 code (see below) |
| `tools/`, `platform/` | GPL-2.0-only | They link `power/`; `falcon_mmio.asm` and `tegra_i2c.*` also come from GPL-2.0-only GpuPing code |
| `tests/` | GPL-2.0-only | They link `power/`, so the test program as a whole is GPL |

Without `power/` the MIT part is usable on its own (`make core` checks that it builds without `power/`).
Power the GPU in your own way; if BOOT_0 reads back as a GM20B, the rest works unchanged.

An executable that uses `power/` (or `tools/`, `platform/`) is GPL-2.0. If you distribute it inside a Windows driver,
for example, you must offer the source that corresponds to that executable.

## Sources examined

| Source | Licence | Basis | Use |
|---|---|---|---|
| nouveau `subdev/privring/gk20a.c` | MIT-style (Copyright (c) 2014 NVIDIA CORPORATION) | header text actually read | register sequence re-expressed in `src/privring.c`; notice kept in `THIRD-PARTY.txt` |
| nouveau `falcon/v1.c` | MIT-style (Copyright (c) 2016 NVIDIA CORPORATION) | same | load / start steps re-expressed in `src/falcon.c`; notice kept |
| nouveau `subdev/top/gk104.c` | MIT-style (Copyright 2016 Red Hat Inc.) | same | only the engine-list address (0x22700, 64 words); no interpretation code used |
| envytools | MIT-style (`COPYING`, several authors, 2013) | `COPYING` read | register meanings and assembling with `envyas` only; no code imported |
| `t210_power.c` (W4T-Windows-Drivers, `test` branch) | **GPL-2.0-only**; header: Copyright (c) 2014-2019 NVIDIA CORPORATION, (C) 2010 Google, Inc., 2026 ruje0504-2 ("Lite power sequencing this file was adapted from") | file read in full on 2026-12-17 | origin of the sequence in `power/` |
| hekate `bdk/power/max7762x.[ch]`, `max77620.h` (CTCaer) and Switchroot nvgpu `platform_gk20a_tegra.c` | GPL-2.0 | hekate headers read; Switchroot as stated in `t210_power.c` (original not checked) | rail ownership / clock-reset-clamp order, via `t210_power.c` |
| GpuPing C sources (`clean/gpuping`) | GPL-2.0-only | SPDX line in each file | reference for the values and steps that ran on hardware |

## Why `power/` is GPL

The code in `power/` was rewritten, but the procedure (rail setup → voltage → GPIO → PLL → clocks → reset → clamp
release, in that order) and the values follow GpuPing, which ran on hardware, and the GPL-2.0 code GpuPing is based on.
Register numbers and values are facts, but the order and structure also match, so distributing it as MIT was avoided.

To make it MIT you would need to:

1. Have someone who has not read the GPL code write it from a plain table of facts (registers, values, order, waits).
2. Build that table from hardware measurements or non-GPL documents.

Even then, someone has to judge whether the separation is sufficient.

## Audit (2026-12-17)

| Check | Result |
|---|---|
| Every source file has an `SPDX-License-Identifier` | yes (Makefile added as MIT) |
| MIT files (`include/`, `src/`, `asm/`) include no GPL header (`power/`, `tools/`, `platform/`) | confirmed |
| MIT core builds without `power/` (`make core`) | confirmed |
| `power/COPYING` is the GPL-2.0 text | present (338 lines) |
| `LICENSE` is MIT, holder `steck0714` | yes |
| nouveau MIT notices (NVIDIA 2014 / 2016) kept in `THIRD-PARTY.txt` | yes |
| Files derived from GPL sources are marked GPL-2.0-only | yes (`power/`, `tools/`, `platform/`, `tests/`) |

Open points that a tool cannot settle:

- **Upstream authors.** `power/` follows `t210_power.c`, whose header names NVIDIA (2014-2019), Google (2010) and ruje0504-2 (2026),
  and which in turn follows hekate (CTCaer) and Switchroot code. `platform/tegra_i2c.*` follows hekate `bdk/soc/i2c.c`.
  The `steck0714` line covers the owner's own work (GpuPing and this restructuring); the upstream lines stay in `power/`.
  Do not remove them when you redistribute. the three hekate files were opened later (GPL version 2; holders in `THIRD-PARTY.txt`), the Switchroot original was not; ruje0504-2's Lite code was not seen.
- **MIT core = relicensed GpuPing code.** `src/falcon.c`, `src/dump.c`, `src/selftest.c`, `asm/falcon_ping.asm` and the register
  map carry over GpuPing's logic and data (GpuPing marks `gpuping.c` GPL-2.0-only because of its power sequence, not because of
  these parts, which come from the MIT nouveau / envytools sources listed above). Only the copyright holder can relicense,
  and the history of `clean/gpuping` (98 commits on `winx-test`, fetched in full) shows only steck0714 and Claude. If anyone
  else ever contributes to those files in GpuPing, ask them before keeping them MIT.
- **Build files.** In GpuPing, `GpuPing.inf` and `build.sh` are marked BSD-2-Clause-Patent (the EDK II convention) and
  `GpuPing.dsc` has no marking. Here `GM20B.inf`, `GM20B.dsc` and `tools/build-uefi.sh` are marked GPL-2.0-only. The owner may
  do that, but the library list in the `.dsc` follows the usual EDK II layout; if you want to stay on the safe side, mark
  those three files BSD-2-Clause-Patent again.
- **GPL-2.0-only vs "or later".** The sources say `-only`, so the files stay `-only`.
- **`com.fuc`** was opened: MIT-style, Copyright 2011 Red Hat Inc. Its MMIO-window protocol is what `tools/falcon_mmio.asm`
  uses, so the notice is now in `THIRD-PARTY.txt` item 4 (the program itself is our own).
- **Upstream headers re-checked on 2026-12-17** (raw files): nouveau `privring/gk20a.c` (NVIDIA 2014, MIT) and `falcon/v1.c`
  (NVIDIA 2016, MIT); hekate `bdk/soc/i2c.c` (naehrwert 2018, CTCaer 2018-2026), `bdk/power/max7762x.c` (naehrwert 2018,
  CTCaer 2019-2020), `bdk/power/max77620.h` (CTCaer 2019-2020): all GPL **version 2 only**, no "or later", which matches
  `GPL-2.0-only` here. Not re-checked: Switchroot nvgpu, ruje0504-2's code.
- **EDK II in `GM20B.efi`.** The UEFI build links EDK II MdePkg libraries (BSD-2-Clause-Patent, `edk2-License.txt` in `dist/`)
  into a GPL-2.0-only program. Whether that combination is fine is a legal judgement call (the patent clause is the
  usual question); decide before you publish the `.efi`.
- **AI-written code.** Its copyright status is unsettled; naming a human author does not change that.

## Cautions

- **GpuPing's `clean/PROVENANCE-ja.md`** (read on 2026-12-17) says the same things as this document about `power/` (GPL-2.0-only,
  following `t210_power.c`), `privring.c` (NVIDIA 2014, MIT-style) and the Red Hat files that were only read. In an earlier
  draft of these notes an "error" in that file was claimed; that claim could not be confirmed and has been removed.
- The code was written by an AI (Claude). The copyright status of AI-written code differs by country and is not settled.
  At the project owner's instruction, `LICENSE` and the `SPDX-FileCopyrightText` lines name **steck0714** as the author. That covers the owner's own contribution only: the GPL-derived files keep the upstream authors' copyright (see below).
- No NVIDIA / Nintendo firmware is included (also excluded by `.gitignore`). The licences of such firmware were not examined.

## URLs consulted

- https://github.com/torvalds/linux/blob/master/drivers/gpu/drm/nouveau/nvkm/subdev/privring/gk20a.c
- https://github.com/torvalds/linux/blob/master/drivers/gpu/drm/nouveau/nvkm/falcon/v1.c
- https://github.com/torvalds/linux/blob/master/drivers/gpu/drm/nouveau/nvkm/subdev/top/gk104.c
- https://github.com/envytools/envytools/blob/master/COPYING
- https://github.com/steck0714/W4T-Windows-Drivers (`drivers/t210-icosa/drivers/TegraGpu/platform/t210_power.c` on the `test` branch; `clean/gpuping` and `clean/PROVENANCE-ja.md` on the `winx-test` branch)

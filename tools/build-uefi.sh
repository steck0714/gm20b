#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
# SPDX-FileCopyrightText: 2026 steck0714
# Author: steck0714 (dumped the GM20B registers and recorded the logs on a real Erista console)
# usage: tools/build-uefi.sh EDK2_DIR   -> build/GM20B.efi (AArch64). Needs built BaseTools and gcc-aarch64-linux-gnu.
set -euo pipefail
[ $# -eq 1 ] && [ -d "$1" ] || { echo "usage: $0 EDK2_DIR" >&2; exit 2; }
ROOT=$(cd "$(dirname "$0")/.." && pwd); EDK2=$(cd "$1" && pwd)
WS=$(mktemp -d); trap 'rm -rf "$WS"' EXIT
mkdir -p "$WS/GM20B" "$WS/Conf" "$ROOT/build"
cp -r "$ROOT"/{GM20B.inf,GM20B.dsc,include,src,power,platform,tools} "$WS/GM20B/"
( cd "$EDK2"; export WORKSPACE="$WS" PACKAGES_PATH="$EDK2:$WS" CONF_PATH="$WS/Conf" EDK_TOOLS_PATH="$EDK2/BaseTools"
  export GCC_AARCH64_PREFIX=aarch64-linux-gnu-
  set --; set +u; . ./edksetup.sh >/dev/null; export PATH="$EDK2/BaseTools/BinWrappers/PosixLike:$PATH"
  build -a AARCH64 -t GCC -b RELEASE -p GM20B/GM20B.dsc >"$WS/build.log" 2>&1 ) || { tail -30 "$WS/build.log"; exit 1; }
cp "$WS/Build/GM20B/RELEASE_GCC/AARCH64/GM20B.efi" "$ROOT/build/"
echo "built build/GM20B.efi"

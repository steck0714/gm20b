#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
# SPDX-FileCopyrightText: 2026 steck0714
# Author: steck0714 (dumped the GM20B registers and recorded the logs on a real Erista console)
# usage: tools/package.sh EDK2_DIR   (after the builds) -> dist/ : binaries together with sources and licences.
set -euo pipefail
[ $# -eq 1 ] && [ -d "$1" ] || { echo "usage: $0 EDK2_DIR" >&2; exit 2; }
ROOT=$(cd "$(dirname "$0")/.." && pwd); EDK2=$(cd "$1" && pwd); D="$ROOT/dist"
rm -rf "$D"; mkdir -p "$D"
cp "$ROOT/build/GM20B.efi" "$ROOT/build/gm20b_linux-arm64" "$D/"
cp "$ROOT/LICENSE" "$ROOT/THIRD-PARTY.txt" "$ROOT/power/COPYING" "$D/"
cp "$EDK2/License.txt" "$D/edk2-License.txt"
# an EDK II checkout inside the repository (as in CI) is not part of our source
EXCL=(); case "$EDK2" in "$ROOT"/*) EXCL=("--exclude=./${EDK2#"$ROOT"/}");; esac
tar -C "$ROOT" --exclude=./build --exclude=./dist --exclude=./.git ${EXCL[@]+"${EXCL[@]}"} -czf "$D/source.tar.gz" .
git -C "$EDK2" rev-parse HEAD > "$D/edk2-commit.txt"
git -C "$EDK2" archive --format=tar.gz -o "$D/edk2-MdePkg-source.tar.gz" HEAD MdePkg License.txt
echo "packaged $D"

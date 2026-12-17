#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
# Author: steck0714 (dumped the GM20B registers and recorded the logs on a real Erista console)
# usage: tools/package.sh EDK2_DIR   (after the builds) -> dist/ : binaries together with sources and licences.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd); EDK2=$(cd "$1" && pwd); D="$ROOT/dist"
rm -rf "$D"; mkdir -p "$D"
cp "$ROOT/build/GM20B.efi" "$ROOT/build/gm20b_linux-arm64" "$D/"
cp "$ROOT/LICENSE" "$ROOT/THIRD-PARTY.txt" "$ROOT/power/COPYING" "$D/"
cp "$EDK2/License.txt" "$D/edk2-License.txt"
tar -C "$ROOT" --exclude=./build --exclude=./dist --exclude=./.git -czf "$D/source.tar.gz" .
git -C "$EDK2" rev-parse HEAD > "$D/edk2-commit.txt"
git -C "$EDK2" archive --format=tar.gz -o "$D/edk2-MdePkg-source.tar.gz" HEAD MdePkg License.txt
echo "packaged $D"

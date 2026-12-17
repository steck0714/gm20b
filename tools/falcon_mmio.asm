// SPDX-License-Identifier: GPL-2.0-only
// SPDX-FileCopyrightText: 2026 steck0714; portions derived from GPL-2.0 sources, see docs/PROVENANCE.md
// SPDX-FileCopyrightText: 2011 Red Hat Inc. (MMIO window protocol of nouveau gr/fuc/com.fuc, MIT; see THIRD-PARTY.txt)
// Author: steck0714 (dumped the GM20B registers and recorded the logs on a real Erista console)
// Our own FECS/GPCCS program: reach GPU registers through the Falcon's MMIO window and record what comes back.
// The window (MMIO_CTRL/RDVAL/WRVAL at +0x728/+0x72c/+0x730, bit31 = pending, bit30 = write, I[] address =
// host offset << 6) is as used by nouveau's gr/fuc/com.fuc (Red Hat, MIT). No vendor firmware.
// D[0] = number of entries, D[4] = entries finished, D[8] = own CAPS read through I[] (addressing self check),
// entries from D[0x10], 16 bytes each: { address | bit30 for write, value to write, value read, last MMIO_CTRL }.
// Assemble: envyas -m falcon -V fuc5 falcon_mmio.asm
mov $r0 0x0
mov $r9 0x4200
iord $r8 I[$r9]
st b32 D[$r0 + 0x8] $r8
ld b32 $r1 D[$r0]
mov $r2 0x10
next:
ld b32 $r3 D[$r2]
ld b32 $r4 D[$r2 + 0x4]
mov $r5 0xcc00
sethi $r5 0x10000
iowr I[$r5] $r4
bset $r3 0x1f
mov $r5 0xca00
sethi $r5 0x10000
iowr I[$r5] $r3
mov $r6 0x4000
wait:
iord $r7 I[$r5]
xbit $r8 $r7 0x1f
bra e #done
sub b32 $r6 0x1
bra ne #wait
done:
mov $r6 0x100
delay:
sub b32 $r6 0x1
bra ne #delay
mov $r9 0xcb00
sethi $r9 0x10000
iord $r8 I[$r9]
st b32 D[$r2 + 0x8] $r8
st b32 D[$r2 + 0xc] $r7
add b32 $r2 0x10
ld b32 $r9 D[$r0 + 0x4]
add b32 $r9 0x1
st b32 D[$r0 + 0x4] $r9
sub b32 $r1 0x1
bra ne #next
exit

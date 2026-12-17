// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 steck0714
// Author: steck0714 (dumped the GM20B registers and recorded the logs on a real Erista console)
// Our own test program for a Falcon v5: D[4] = D[0] + 0x57344321, then halt. No vendor firmware involved.
// Assemble: envyas -m falcon -V fuc5 falcon_ping.asm   (envytools, f102b82)
// The resulting 20 bytes are embedded in src/selftest.c.
mov $r1 0x0
ld b32 $r2 D[$r1]
mov $r3 0x4321
sethi $r3 0x57340000
add b32 $r2 $r2 $r3
st b32 D[$r1 + 0x4] $r2
exit

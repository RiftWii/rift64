// SPDX-FileCopyrightText: 2026 RiftWii contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Native stand-ins for a few hot game functions. A game's own Yaz0
// decompressor is plain CPU work: unpacking Ocarina of Time's pause-menu
// files took about a third of a second of emulated N64 time on every first
// pause, with the picture frozen. Rift64 runs its own decoder instead, reading
// the ROM cache directly, so the game's call returns at once.
#ifndef RIFT64_HLE_H
#define RIFT64_HLE_H

#ifdef __cplusplus
extern "C" {
#endif

// Picks this ROM's hooks (by its header CRCs). Call after a ROM is loaded.
void rift64_hle_select(unsigned int crc1, unsigned int crc2);

// The recompiler asks this for each instruction: nonzero when `pc` is the
// entry of a hooked function whose code in RDRAM is exactly what was
// expected (an overlay or another version at that address does not match).
int rift64_hle_hooked(unsigned int pc, unsigned int instruction);

// Runs the native version of the function entered at `pc`, using the MIPS
// argument registers. Returns the caller's return address, or 0 to run the
// game's own code instead (nothing was changed in that case, or the game's
// code will redo the same work).
unsigned int rift64_hle_call(unsigned int pc);

#ifdef __cplusplus
}
#endif

#endif

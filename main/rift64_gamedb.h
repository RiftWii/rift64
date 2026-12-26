// SPDX-FileCopyrightText: 2026 RiftWii contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Per-game settings from Mupen64Plus's game database (rift64_gamedb.c,
// made by tools/make_gamedb.py), looked up by the two CRCs in a ROM's header.
#ifndef RIFT64_GAMEDB_H
#define RIFT64_GAMEDB_H

#ifdef __cplusplus
extern "C" {
#endif

enum {
	RIFT64_SAVE_AUTO = 0,
	RIFT64_EEPROM_4K,
	RIFT64_EEPROM_16K,
	RIFT64_SAVE_SRAM,
	RIFT64_SAVE_FLASHRAM,
	RIFT64_SAVE_NONE
};

typedef struct {
	unsigned int crc1, crc2;
	unsigned char saveType;    // RIFT64_SAVE_* or RIFT64_EEPROM_*
	unsigned char countPerOp;  // 0: the player's setting
	unsigned char verified;    // GoodName marks this dump [!]
} Rift64GameEntry;

typedef struct {
	unsigned int crc1, crc2;
	unsigned int branchPc, branchOpcode, yieldOpcode;
	unsigned int runQueue, queueTail;
} Rift64IdleLoop;

const Rift64IdleLoop* rift64_gamedb_idle_loop(unsigned int crc1, unsigned int crc2,
                                              unsigned int pc, unsigned int opcode);

// CP0 Count ticks before a graphics FullSync raises MI's DP interrupt.
unsigned int rift64_gamedb_dp_interrupt_delay(unsigned int crc1, unsigned int crc2);

extern const Rift64GameEntry rift64_gamedb[];
extern const unsigned int rift64_gamedb_count;

// The entry for this ROM, or NULL when the database doesn't list it.
const Rift64GameEntry* rift64_gamedb_find(unsigned int crc1, unsigned int crc2);

#ifdef __cplusplus
}
#endif

#endif

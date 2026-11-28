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
	RIFT64_EEPROM_UNKNOWN = 0,
	RIFT64_EEPROM_4K = 1,
	RIFT64_EEPROM_16K = 2
};

typedef struct {
	unsigned int crc1, crc2;
	unsigned char eeprom;      // RIFT64_EEPROM_*
	unsigned char countPerOp;  // 0: the player's setting
} Rift64GameEntry;

extern const Rift64GameEntry rift64_gamedb[];
extern const unsigned int rift64_gamedb_count;

// The entry for this ROM, or NULL when the database doesn't list it.
const Rift64GameEntry* rift64_gamedb_find(unsigned int crc1, unsigned int crc2);

#ifdef __cplusplus
}
#endif

#endif

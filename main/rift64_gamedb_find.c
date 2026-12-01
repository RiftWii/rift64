// SPDX-FileCopyrightText: 2026 RiftWii contributors
// SPDX-License-Identifier: GPL-2.0-or-later
#include <stddef.h>

#include "rift64_gamedb.h"

static int compare(const Rift64GameEntry* entry, unsigned int crc1, unsigned int crc2) {
	if (entry->crc1 != crc1) return entry->crc1 < crc1 ? -1 : 1;
	if (entry->crc2 != crc2) return entry->crc2 < crc2 ? -1 : 1;
	return 0;
}

const Rift64GameEntry* rift64_gamedb_find(unsigned int crc1, unsigned int crc2) {
	unsigned int low = 0, high = rift64_gamedb_count;
	while (low < high) {
		const unsigned int middle = low + (high - low) / 2;
		const int order = compare(&rift64_gamedb[middle], crc1, crc2);
		if (order == 0) return &rift64_gamedb[middle];
		if (order < 0) low = middle + 1;
		else high = middle;
	}
	return NULL;
}

// Retail libultra yield loops verified at these PCs. Queue values are N64
// virtual addresses, including the address of the empty-queue sentinel.
static const Rift64IdleLoop idleLoops[] = {
	// Doom 64 (USA, Rev 1): the startup idle thread.
	{0x423e96f4, 0xce88f05b, 0x800056f8, 0x1000fffd, 0x0c00eb40, 0x8005ea38, 0x8005ea30},
	// 1080 Snowboarding (Japan, USA): two waits for a frame-completion flag.
	{0x1fbaf161, 0x2c1c54f1, 0x800ef5c4, 0x11cffffa, 0x0c0475e0, 0x80094e78, 0x80094e70},
	{0x1fbaf161, 0x2c1c54f1, 0x800f04e8, 0x1218fffb, 0x0c0475e0, 0x80094e78, 0x80094e70},
};

const Rift64IdleLoop* rift64_gamedb_idle_loop(unsigned int crc1, unsigned int crc2,
                                              unsigned int pc, unsigned int opcode) {
	for (size_t i = 0; i < sizeof(idleLoops) / sizeof(idleLoops[0]); ++i) {
		const Rift64IdleLoop* idle = &idleLoops[i];
		if (idle->branchPc == pc && idle->branchOpcode == opcode &&
		    idle->crc1 == crc1 && idle->crc2 == crc2)
			return idle;
	}
	return NULL;
}

unsigned int rift64_gamedb_dp_interrupt_delay(unsigned int crc1, unsigned int crc2)
{
	static const unsigned int kirbyCrcs[][2] = {
		{0x46039fb4, 0x0337822c}, // USA
		{0x0d93ba11, 0x683868a6}, // Europe
		{0xc1d702bd, 0x6d416547}, // Japan 1.0
		{0xca1bb86f, 0x41cca5c5}, // Japan 1.1
		{0x0c581c7a, 0x3d6e20e4}, // Japan 1.2
		{0xbcb1f89f, 0x060752a2}, // Japan 1.3
	};

	// Kirby's scheduler attaches the framebuffer in a separate message.
	// That message must be processed before the graphics task completes.
	for (size_t i = 0; i < sizeof(kirbyCrcs) / sizeof(kirbyCrcs[0]); ++i) {
		if (kirbyCrcs[i][0] == crc1 && kirbyCrcs[i][1] == crc2)
			return 4000;
	}
	return 0;
}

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

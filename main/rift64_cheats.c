// SPDX-License-Identifier: GPL-2.0-or-later
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>
#include "rift64_cheats.h"
#include "rift64_game_profile.h"
#include "../fileBrowser/fileBrowser.h"
#include "../fileBrowser/fileBrowser-libfat.h"
#include "../gc_memory/dma.h"
#include "../gc_memory/memory.h"

enum { MAX_WRITES = 256, MAX_BYTES = 8192 };

typedef struct {
	unsigned address, value, type;
} Code;

typedef struct {
	char name[25], label[32];
	int first, end;
} Group;

static Group groups[CHEAT_LIMIT];
static Code codes[MAX_WRITES];
static int count, used, startup;
static unsigned enabled;
static char config[64];
static uint32_t checksum;

// Expand repeats once so the cost per frame is bounded even for bad files.
static int parse(char* text)
{
	int repeat = 1, step = 0, delta = 0, pending = 0;
	count = used = 0;
	for (char* line = strtok(text, "\r\n"); line; line = strtok(NULL, "\r\n")) {
		if (*line == '#') continue;
		size_t n = strlen(line);
		if (*line == '[') {
			if (pending || count == CHEAT_LIMIT || n < 3 || n > 26 || line[n-1] != ']')
				return 0;
			line[n-1] = 0;
			Group* group = &groups[count++];
			strcpy(group->name, line + 1);
			group->first = group->end = used;
			pending = 1;
			continue;
		}
		const char* hex = "0123456789abcdefABCDEF";
		if (!count || n != 13 || line[8] != ' ' || strspn(line, hex) != 8 ||
		    strspn(line + 9, hex) != 4) return 0;
		unsigned word = strtoul(line, NULL, 16);
		unsigned value = strtoul(line + 9, NULL, 16);
		unsigned type = word >> 24, address = word & 0xffffff;
		if (type == 0x50) {
			if (pending > 1 || address > 0xffff || address < 256) return 0;
			repeat = address >> 8;
			step = address & 255;
			delta = value;
			pending = 3;
			continue;
		}
		if (type >= 0xd0 && type <= 0xd3) {
			if (pending > 1) return 0;
			pending = 2;
		} else if (type == 0x80 || type == 0x81 || type == 0xa0 || type == 0xa1)
			pending = 0;
		else return 0;

		for (int i = 0; i < repeat; ++i) {
			if (used == MAX_WRITES || address >= sizeof(rdram) || ((type & 1) && (address & 1)))
				return 0;
			codes[used++] = (Code){address, value & ((type & 1) ? 65535 : 255), type};
			address += step;
			value += delta;
		}
		groups[count-1].end = used;
		repeat = 1;
		step = delta = 0;
	}
	return !pending;
}

void cheats_load(unsigned crc1, unsigned crc2)
{
	static char text[MAX_BYTES + 1];
	char path[64], backup[FILE_BROWSER_MAX_PATH_LEN + 5];
	count = 0;
	enabled = 0;
	startup = 180;
	snprintf(path, sizeof(path), "%s/cheats/%08X-%08X.txt", rift64_profile_root(), crc1, crc2);
	FILE* in = fopen(path, "rb");
	if (!in) return;
	size_t size = fread(text, 1, sizeof(text), in);
	int ok = !ferror(in) && size <= MAX_BYTES;
	fclose(in);
	for (size_t i = 0; ok && i < size; ++i)
		ok = (text[i] >= 32 && text[i] <= 126) || text[i] == '\r' || text[i] == '\n';
	if (!ok) return;
	checksum = crc32(0, (const Bytef*)text, size);
	text[size] = 0;
	if (!parse(text)) {
		count = 0;
		return;
	}
	// Editing or reordering the list resets all choices.
	snprintf(config, sizeof(config), "%s/cheats/%08X-%08X.cfg", rift64_profile_root(), crc1, crc2);
	in = fopen(fileBrowser_libfat_saveSource(config, backup), "rb");
	if (!in) return;
	unsigned char record[6];
	if (fread(record, 1, sizeof(record), in) == sizeof(record) &&
	    !memcmp(record, &checksum, 4))
		enabled = ((record[4] << 8) | record[5]) & ((1u << count) - 1);
	fclose(in);
}

int cheats_list(const char** labels)
{
	for (int i = 0; i < count; ++i) {
		Group* g = &groups[i];
		snprintf(g->label, sizeof(g->label), "%s  %s", enabled & (1u << i) ? "On" : "Off", g->name);
		labels[i] = g->label;
	}
	return count;
}

int cheats_toggle(int index)
{
	if (index < 0 || index >= count) return 0;
	unsigned next = enabled ^ (1u << index);
	unsigned char record[6];
	memcpy(record, &checksum, 4);
	record[4] = next >> 8;
	record[5] = next;
	char tmp[72];
	snprintf(tmp, sizeof(tmp), "%s.tmp", config);
	FILE* out = fopen(tmp, "wb");
	if (!out) return 0;
	int ok = fwrite(record, 1, sizeof(record), out) == sizeof(record);
	if (fclose(out) || !ok || !fileBrowser_libfat_replaceSave(config, tmp)) {
		remove(tmp);
		return 0;
	}
	enabled = next;
	return 1;
}

void cheats_apply(void)
{
	// The boot code probes RAM. A forced value during that check can
	// prevent a game from starting with remembered cheats enabled.
	if (startup) {
		--startup;
		return;
	}
	if (!enabled) return;
	for (int i = 0; i < count; ++i) {
		if (!(enabled & (1u << i))) continue;
		for (int j = groups[i].first; j < groups[i].end; ++j) {
			Code c = codes[j];
			unsigned char* p = rdramb + c.address;
			unsigned old = c.type & 1 ? (p[0] << 8) | p[1] : p[0];
			if (c.type >= 0xd0) {
				int equal = old == c.value;
				if ((c.type & 2) ? equal : !equal) ++j;
			} else if (old != c.value) {
				if (c.type & 1) *p++ = c.value >> 8;
				*p = c.value;
				dma_invalidate_ram_code(c.address, 1 + (c.type & 1));
			}
		}
	}
}

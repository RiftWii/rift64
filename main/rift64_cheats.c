// SPDX-FileCopyrightText: 2026 RiftWii contributors
// SPDX-License-Identifier: GPL-2.0-or-later
#include <stdbool.h>
#include <stdint.h>
#include "rom.h"
#include <stdlib.h>
#include <string.h>
#include <zlib.h>
#include "rift64_cheats.h"
#include "rift64_game_profile.h"
#include "../fileBrowser/fileBrowser.h"
#include "../fileBrowser/fileBrowser-libfat.h"
#include "../gc_memory/dma.h"
#include "../gc_memory/memory.h"

enum { MAX_WRITES = 2048, MAX_BYTES = 65536 };

typedef struct {
	unsigned address, value, type;
} Code;

typedef struct {
	uint32_t name, codes;
} Choice;

typedef struct {
	char name[25], label[32];
	int first, end, enabled;
	Choice key;
} Group;

typedef struct {
	int repeat, step, delta, pending;
} Sequence;

static Group groups[CHEAT_LIMIT];
static Code codes[MAX_WRITES];
static int count, used, startup, skipped, enabled;
static char config[64];

static char* trim(char* line)
{
	line += strspn(line, " \t");
	size_t n = strlen(line);
	while (n && (line[n-1] == ' ' || line[n-1] == '\t')) line[--n] = 0;
	return line;
}

// Expand repeats once so the cost per frame is bounded even for bad files.
static int add_code(char* line, Sequence* state)
{
	const char* hex = "0123456789abcdefABCDEF";
	if (strspn(line, hex) != 8 || (line[8] != ' ' && line[8] != '\t')) return 0;
	unsigned word = strtoul(line, NULL, 16);
	char* digits = trim(line + 8);
	if (strlen(digits) != 4 || strspn(digits, hex) != 4) return 0;
	unsigned value = strtoul(digits, NULL, 16);
	unsigned type = word >> 24, address = word & 0xffffff;
	if (type == 0x50) {
		if (state->pending || address > 0xffff || address < 256) return 0;
		state->repeat = address >> 8;
		state->step = address & 255;
		state->delta = value;
		state->pending = 3;
		return 1;
	}
	if (type >= 0xd0 && type <= 0xd3) {
		if (state->pending) return 0;
		state->pending = 2;
	} else if (type == 0x80 || type == 0x81 || type == 0xa0 || type == 0xa1)
		state->pending = 0;
	else return 0;

	for (int i = 0; i < state->repeat; ++i) {
		if (used == MAX_WRITES || address >= sizeof(rdram) || ((type & 1) && (address & 1)))
			return 0;
		codes[used++] = (Code){address, value & ((type & 1) ? 65535 : 255), type};
		address += state->step;
		value += state->delta;
	}
	state->repeat = 1;
	state->step = state->delta = 0;
	return 1;
}

static int matches(Choice key, const Choice* list, int length)
{
	for (int i = 0; i < length; ++i)
		if (key.name == list[i].name && key.codes == list[i].codes) return 1;
	return 0;
}

static void parse(char* text)
{
	Sequence state = {1};
	Group* group = NULL;
	int valid = 0, started = 0;
	used = 0;
	for (char* line = strtok(text, "\r\n"); ; line = strtok(NULL, "\r\n")) {
		if (line) {
			line = trim(line);
			if (*line != '[') {
				char* comment = strstr(line, "//");
				if (comment) *comment = 0;
				line[strcspn(line, "#;")] = 0;
				if (!*line) continue;
				if (valid) valid = add_code(line, &state);
				continue;
			}
		}

		// A bad line can be a missing condition. Never run part of a cheat.
		if (started) {
			if (valid && !state.pending && used > group->first) {
				group->end = used;
				group->key.codes = crc32(0, (const Bytef*)&codes[group->first],
				                         (used - group->first) * sizeof(Code));
				for (int i = 0; i < count; ++i)
					if (matches(group->key, &groups[i].key, 1)) valid = 0;
			} else valid = 0;
			if (valid) ++count;
			else {
				if (group) used = group->first;
				++skipped;
			}
		}
		if (!line) break;
		started = 1;
		group = NULL;
		valid = 0;
		char* end = strchr(line, ']');
		if (!end || count == CHEAT_LIMIT) continue;
		*end = 0;
		char* tail = trim(end + 1);
		if (*tail && *tail != '#' && *tail != ';' && strncmp(tail, "//", 2)) continue;
		char* name = trim(line + 1);
		if (!*name) continue;
		group = &groups[count];
		group->first = used;
		group->enabled = 0;
		group->key.name = crc32(0, (const Bytef*)name, strlen(name));
		size_t n = 0;
		for (const unsigned char* p = (unsigned char*)name; *p && n < sizeof(group->name)-1; ++p) {
			if ((*p & 0xc0) == 0x80) continue;
			group->name[n++] = *p >= 32 && *p < 127 ? *p : '?';
		}
		group->name[n] = 0;
		state = (Sequence){1};
		valid = 1;
	}
}

void cheats_load(unsigned crc1, unsigned crc2)
{
	char path[96], backup[FILE_BROWSER_MAX_PATH_LEN + 5];
	count = skipped = enabled = 0;
	startup = 180;
	snprintf(path, sizeof(path), "%s/cheats/%08X-%08X.txt", rift64_profile_root(), crc1, crc2);
	FILE* in = fopen(path, "rb");
	if (!in) {
		snprintf(path, sizeof(path), "%s/cheats/%.20s%s.txt", rift64_profile_root(),
		         ROM_SETTINGS.goodname, saveregionstr());
		in = fopen(path, "rb");
	}
	if (!in) return;
	char* text = malloc(MAX_BYTES + 1);
	if (text) {
		size_t size = fread(text, 1, MAX_BYTES + 1, in);
		if (!ferror(in) && size <= MAX_BYTES) {
			for (size_t i = 0; i < size; ++i)
				if (!text[i]) text[i] = '?';
			text[size] = 0;
			parse(text + (size >= 3 && !memcmp(text, "\xef\xbb\xbf", 3) ? 3 : 0));
		}
		free(text);
	}
	fclose(in);
	if (!count) return;

	snprintf(config, sizeof(config), "%s/cheats/%08X-%08X.cfg", rift64_profile_root(), crc1, crc2);
	in = fopen(fileBrowser_libfat_saveSource(config, backup), "rb");
	if (!in) return;
	Choice list[CHEAT_LIMIT];
	uint32_t checksum;
	int ok = fread(&checksum, sizeof(checksum), 1, in) == 1;
	size_t bytes = fread(list, 1, sizeof(list), in);
	if (ok && bytes % sizeof(Choice) == 0 && fgetc(in) == EOF && !ferror(in) &&
	    checksum == crc32(0, (const Bytef*)list, bytes)) {
		for (int i = 0; i < count; ++i) {
			groups[i].enabled = matches(groups[i].key, list, bytes / sizeof(Choice));
			enabled += groups[i].enabled;
		}
	}
	fclose(in);
}

int cheats_skipped(void)
{
	return skipped;
}

int cheats_list(const char** labels)
{
	for (int i = 0; i < count; ++i) {
		Group* g = &groups[i];
		snprintf(g->label, sizeof(g->label), "%s  %s", g->enabled ? "On" : "Off", g->name);
		labels[i] = g->label;
	}
	return count;
}

int cheats_toggle(int index)
{
	if (index < 0 || index >= count) return 0;
	Choice list[CHEAT_LIMIT];
	int length = 0;
	for (int i = 0; i < count; ++i)
		if (groups[i].enabled != (i == index)) list[length++] = groups[i].key;
	size_t bytes = length * sizeof(Choice);
	uint32_t checksum = crc32(0, (const Bytef*)list, bytes);
	char tmp[72];
	snprintf(tmp, sizeof(tmp), "%s.tmp", config);
	FILE* out = fopen(tmp, "wb");
	if (!out) return 0;
	int ok = fwrite(&checksum, sizeof(checksum), 1, out) == 1 &&
	         fwrite(list, 1, bytes, out) == bytes;
	if (fclose(out) || !ok || !fileBrowser_libfat_replaceSave(config, tmp)) {
		remove(tmp);
		return 0;
	}
	groups[index].enabled ^= 1;
	enabled = length;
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
		if (!groups[i].enabled) continue;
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

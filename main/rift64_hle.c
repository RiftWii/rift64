// SPDX-FileCopyrightText: 2026 RiftWii contributors
// SPDX-License-Identifier: GPL-2.0-or-later
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include "rift64_hle.h"
#include "ROM-Cache.h"
#include "rom.h"
#include "../gc_memory/dma.h"
#include "../gc_memory/memory.h"
#include "../r4300/r4300.h"
#include "../r4300/ppc/Wrappers.h"

#ifdef RIFT64_PROFILE
extern volatile unsigned int rift64_sample_stage;
#endif

#ifdef USE_EXPANSION
#define RDRAM_BYTES 0x800000u
#else
#define RDRAM_BYTES 0x400000u
#endif

// A hooked function: the ROM it belongs to, its entry and its exact code
// there, compared word for word before the hook is used.
typedef struct {
	unsigned int crc1, crc2;
	unsigned int entry;
	const unsigned int* code;
	unsigned int words;
} HleHook;

// Ocarina of Time 1.2's Yaz0_Decompress(romStart, dest, compressedSize),
// as zeldaret/oot names it: it sets up its read-ahead buffer and calls the
// decoder, which fetches the compressed data from the cartridge in pieces.
static const unsigned int ootYaz0Decompress12[] = {
	0x27BDFFE8, 0xAFBF0014, 0xAFA5001C, 0x3C018001, 0xAC248ED4, 0x3C018001,
	0xAC268ED8, 0x3C0E8001, 0x25CE8ED0, 0x3C018001, 0x0C00043C, 0xAC2E8ED0,
	0x00402025, 0x0C00049F, 0x8FA5001C, 0x8FBF0014, 0x27BD0018, 0x03E00008,
	0x00000000,
};

static const HleHook hooks[] = {
	{0x693BA2AE, 0xB7F14E9F, 0x800013E4, ootYaz0Decompress12,
	 sizeof(ootYaz0Decompress12) / sizeof(ootYaz0Decompress12[0])},
};

static const HleHook* activeHook;

static unsigned int waits;

void rift64_hle_select(unsigned int crc1, unsigned int crc2)
{
	activeHook = NULL;
	waits = 0;
	for (size_t i = 0; i < sizeof(hooks) / sizeof(hooks[0]); ++i)
		if (hooks[i].crc1 == crc1 && hooks[i].crc2 == crc2)
			activeHook = &hooks[i];
}

// A KSEG0 or KSEG1 address as an RDRAM offset, or -1 for anything else
// (TLB-mapped addresses are left to the game's own code).
static long rdram_offset(unsigned int address)
{
	if (address < 0x80000000u || address >= 0xC0000000u)
		return -1;
	const unsigned int physical = address & 0x1FFFFFFFu;
	return physical < RDRAM_BYTES ? (long)physical : -1;
}

int rift64_hle_hooked(unsigned int pc)
{
	if (!activeHook || pc != activeHook->entry)
		return 0;
	const long offset = rdram_offset(pc);
	if (offset < 0 || offset + activeHook->words * 4 > RDRAM_BYTES)
		return 0;
	for (unsigned int i = 0; i < activeHook->words; ++i)
	{
		const unsigned char* word = rdramb + offset + i * 4;
		const unsigned int value = ((unsigned int)word[0] << 24) | ((unsigned int)word[1] << 16) |
		                           ((unsigned int)word[2] << 8) | word[3];
		if (value != activeHook->code[i])
			return 0;
	}
	return 1;
}

// The compressed stream, read from the ROM cache a window at a time.
typedef struct {
	unsigned int romNext;   // next ROM offset to fetch
	unsigned int romLeft;   // compressed bytes not fetched yet
	unsigned int at, end;   // read position and fill level of `window`
	unsigned char window[16 * 1024];
} Yaz0Input;

static bool yaz0_byte(Yaz0Input* input, unsigned char* value)
{
	if (input->at == input->end)
	{
		if (!input->romLeft)
			return false;
		const unsigned int count = input->romLeft < sizeof(input->window) ?
		                           input->romLeft : (unsigned int)sizeof(input->window);
		ROMCache_read(input->window, input->romNext, count);
		input->romNext += count;
		input->romLeft -= count;
		input->at = 0;
		input->end = count;
	}
	*value = input->window[input->at++];
	return true;
}

static Yaz0Input yaz0Input;

// Decodes the Yaz0 file at `romStart` (at most `compressedSize` bytes) into
// RDRAM at `destination`. Returns false, having written nothing, when the
// header or the bounds are wrong; a damaged stream found later stops the
// decode and the game's own decoder then redoes it from the start.
static bool yaz0_decompress(unsigned int romStart, unsigned int destination, unsigned int compressedSize)
{
	const long out = rdram_offset(destination);
	if (out < 0 || compressedSize < 16 || romStart >= (unsigned int)rom_length ||
	    compressedSize > (unsigned int)rom_length - romStart)
		return false;

	Yaz0Input* input = &yaz0Input;
	input->romNext = romStart;
	input->romLeft = compressedSize;
	input->at = input->end = 0;

	unsigned char header[16];
	for (int i = 0; i < 16; ++i)
		if (!yaz0_byte(input, &header[i]))
			return false;
	if (memcmp(header, "Yaz0", 4) != 0)
		return false;
	const unsigned int size = ((unsigned int)header[4] << 24) | ((unsigned int)header[5] << 16) |
	                          ((unsigned int)header[6] << 8) | header[7];
	if (size > RDRAM_BYTES - (unsigned int)out)
		return false;
	// Never write over the decompressor being replaced (the game would not).
	const unsigned int entry = activeHook->entry & 0x1FFFFFFFu;
	if ((unsigned int)out < entry + activeHook->words * 4 && entry < (unsigned int)out + size)
		return false;

	unsigned char* const start = rdramb + out;
	unsigned char* const finish = start + size;
	unsigned char* write = start;
	unsigned char flags = 0;
	int flagBits = 0;
	while (write < finish)
	{
		if (!flagBits)
		{
			if (!yaz0_byte(input, &flags))
				break;
			flagBits = 8;
		}
		const bool literal = (flags & 0x80) != 0;
		flags <<= 1;
		--flagBits;
		unsigned char first, second;
		if (literal)
		{
			if (!yaz0_byte(input, &first))
				break;
			*write++ = first;
			continue;
		}
		// A back reference: 12 bits of distance (minus one) and a 4-bit
		// length (plus two), or an extra length byte (plus 18) when it is 0.
		if (!yaz0_byte(input, &first) || !yaz0_byte(input, &second))
			break;
		const unsigned int distance = (((unsigned int)(first & 0x0F) << 8) | second) + 1;
		unsigned int length = first >> 4;
		if (length)
			length += 2;
		else
		{
			unsigned char extra;
			if (!yaz0_byte(input, &extra))
				break;
			length = (unsigned int)extra + 0x12;
		}
		// The game copies from RDRAM before its output too; stay inside it.
		if (distance > (unsigned int)(write - rdramb) || length > (unsigned int)(finish - write))
			break;
		const unsigned char* from = write - distance;
		while (length--)
			*write++ = *from++;  // byte by byte: the copy may overlap itself
	}

	// The output may be code (Ocarina's pause menu is an overlay): drop any
	// translation of what was there, as a PI transfer into RDRAM does.
	dma_invalidate_ram_code((unsigned int)out, (unsigned int)(write - start));
	return write == finish;
}

// How many times one call may wait for the ROM cache (each wait runs to the
// next N64 event, a VI at most): about ten seconds, then the game's own code.
#define HLE_MAX_WAITS 600
// Bigger files are left to the game: the ROM cache (16 MB) must hold one
// whole while it waits for the pages.
#define HLE_MAX_COMPRESSED (4u * 1024 * 1024)

unsigned int rift64_hle_call(unsigned int pc)
{
	if (!rift64_hle_hooked(pc) || dma_pi_transfer_pending())
		return 0;
	// DmaMgr passes cartridge offsets (without the PI's 0x10000000 base).
	const unsigned int romStart = (unsigned int)reg[4];
	const unsigned int destination = (unsigned int)reg[5];
	const unsigned int compressedSize = (unsigned int)reg[6];
	const unsigned int returnAddress = (unsigned int)reg[31];
	if (romStart >= (unsigned int)rom_length || compressedSize > (unsigned int)rom_length - romStart ||
	    compressedSize > HLE_MAX_COMPRESSED || !returnAddress)
		return 0;

	// Count the instructions up to this entry, as dyna_update_count would
	// (a call arrives with last_addr at the entry, so normally none).
	if (pc >= last_addr)
		reg_cop0[9] += ((pc - last_addr) >> 2) * count_per_op_live;
	last_addr = pc;

	// Reading the SD card here would stop the emulator for the whole read.
	// Instead the missing pages are read in the background while emulated
	// time runs on to the next event; the dispatcher comes back to this entry
	// afterwards (or the interrupt it takes returns here).
	if (!ROMCache_range_ready(romStart, compressedSize))
	{
		if (++waits <= HLE_MAX_WAITS && dyna_wait_for_next_event())
			return pc;
		waits = 0;
		return 0;
	}
	waits = 0;
#ifdef RIFT64_PROFILE
	rift64_sample_stage = 1;  // the PC sampler in main/timers.c
#endif
	const bool decoded = yaz0_decompress(romStart, destination, compressedSize);
#ifdef RIFT64_PROFILE
	rift64_sample_stage = 0;
#endif
	if (!decoded)
		return 0;
	return returnAddress;
}

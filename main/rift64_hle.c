// SPDX-FileCopyrightText: 2026 RiftWii contributors
// SPDX-License-Identifier: GPL-2.0-or-later
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "rift64_hle.h"
#include "rift64_jpeg.h"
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

typedef enum {
	HLE_YAZ0, HLE_JPEG, HLE_DMA_HINT, HLE_BZERO, HLE_MIO0,
} HleAction;

// A hooked function: the ROM it belongs to, its entry and its exact code
// there, compared word for word before the hook is used.
typedef struct {
	unsigned int crc1, crc2;
	unsigned int entry;
	const unsigned int* code;
	unsigned int words;
	HleAction action;
	unsigned int dataAddress, dataCount;
} HleHook;

// This libultra leaf is the same in Kirby 64 and Mario 64. Match through
// the return delay slot so other library versions keep running guest code.
static const unsigned int libultraBzero[] = {
	0x28A1000C, 0x1420001D, 0x00041823, 0x30630003, 0x10600003, 0x00A32823,
	0xA8800000, 0x00832021, 0x2401FFE0, 0x00A13824, 0x10E0000C, 0x00A72823,
	0x00E43821, 0x24840020, 0xAC80FFE0, 0xAC80FFE4, 0xAC80FFE8, 0xAC80FFEC,
	0xAC80FFF0, 0xAC80FFF4, 0xAC80FFF8, 0x1487FFF7, 0xAC80FFFC, 0x2401FFFC,
	0x00A13824, 0x10E00005, 0x00A72823, 0x00E43821, 0x24840004, 0x1487FFFE,
	0xAC80FFFC, 0x18A00005, 0x00000000, 0x00A42821, 0x24840001, 0x1485FFFE,
	0xA080FFFF, 0x03E00008, 0x00000000,
};

static const HleHook bzeroHook = {
	0, 0, 0, libultraBzero, sizeof(libultraBzero) / sizeof(libultraBzero[0]), HLE_BZERO, 0, 0,
};

// Mario 64's leaf decoder, including all branches and the return delay slot.
static const unsigned int sm64Mio0Us[] = {
	0x8C980004, 0x8C870008, 0x8C99000C, 0x00003025, 0x0305C020, 0x00E43820,
	0x0324C820, 0x20840010, 0x14C00004, 0x00000000, 0x8C880000, 0x24060020,
	0x20840004, 0x0100482A, 0x11200007, 0x00000000, 0x832A0000, 0x23390001,
	0xA0AA0000, 0x20A50001, 0x1000000E, 0x00000000, 0x94EA0000, 0x20E70002,
	0x000A5B02, 0x314A0FFF, 0x00AA4822, 0x216B0003, 0x812AFFFF, 0x216BFFFF,
	0x21290001, 0xA0AA0000, 0x20A50001, 0x1560FFFA, 0x00000000, 0x00084040,
	0x20C6FFFF, 0x14B8FFE2, 0x00000000, 0x03E00008, 0x00000000,
};

// Ocarina of Time 1.2's Yaz0_Decompress(romStart, dest, compressedSize),
// as zeldaret/oot names it: it sets up its read-ahead buffer and calls the
// decoder, which fetches the compressed data from the cartridge in pieces.
static const unsigned int ootYaz0Decompress12[] = {
	0x27BDFFE8, 0xAFBF0014, 0xAFA5001C, 0x3C018001, 0xAC248ED4, 0x3C018001,
	0xAC268ED8, 0x3C0E8001, 0x25CE8ED0, 0x3C018001, 0x0C00043C, 0xAC2E8ED0,
	0x00402025, 0x0C00049F, 0x8FA5001C, 0x8FBF0014, 0x27BD0018, 0x03E00008,
	0x00000000,
};


// Decode and all three helpers are contiguous in this version. Check the
// whole call chain, not just the prologue of the function being replaced.
static const unsigned int ootJpegDecode12[] = {
	0x27BDFF98, 0xAFBF003C, 0xAFBE0038, 0xAFB70034, 0xAFB60030, 0xAFB5002C,
	0xAFB40028, 0xAFB30024, 0xAFB20020, 0xAFB1001C, 0xAFB00018, 0xAFA70074,
	0xAFA00058, 0x8C8F0000, 0x3C018013, 0x30EE00FF, 0xAC2FC380, 0x90980004,
	0x01C03825, 0x00A08825, 0x17000003, 0x00C0B025, 0x10000007, 0x24020002,
	0x90990005, 0x24010001, 0x24020004, 0x17210002, 0x24080080, 0xAFA80058,
	0x8C940008, 0x8C95000C, 0x8C970010, 0x14E0000E, 0x8C9E0014, 0x3C018013,
	0xAC20C384, 0x3C018013, 0x24090020, 0xA029C388, 0x3C018013, 0xAC20C38C,
	0x3C018013, 0xA020C389, 0xA7A00064, 0xA7A00062, 0x10000014, 0xA7A00060,
	0x8FAA0078, 0x3C018013, 0x8D4B0000, 0xAC2BC384, 0x914C0004, 0x3C018013,
	0xA02CC388, 0x8D4D0008, 0x3C018013, 0xAC2DC38C, 0x914E0005, 0x3C018013,
	0xA02EC389, 0x854F000C, 0xA7AF0064, 0x8558000E, 0xA7B80062, 0x85590010,
	0xA7B90060, 0x12C00026, 0x00409025, 0x27B30064, 0x1240000C, 0x00008025,
	0x02802025, 0x02A02825, 0x02203025, 0x0C033DFA, 0x02603825, 0x10400003,
	0x26100001, 0x1000002E, 0x24020002, 0x1612FFF6, 0x26310080, 0x02E02025,
	0x03C02825, 0x02203025, 0x0C033DFA, 0x27A70062, 0x10400003, 0x26310080,
	0x10000023, 0x24020002, 0x02E02025, 0x03C02825, 0x02203025, 0x0C033DFA,
	0x27A70060, 0x10400003, 0x8FA80058, 0x1000001A, 0x24020002, 0x26D6FFFF,
	0x26310080, 0x00084840, 0x16C0FFDD, 0x02298821, 0x3C0B8013, 0x8FA30078,
	0x8D6BC384, 0x3C0C8013, 0x3C0D8013, 0xAC6B0000, 0x918CC388, 0x3C0E8013,
	0x00001025, 0xA06C0004, 0x8DADC38C, 0xAC6D0008, 0x91CEC389, 0xA06E0005,
	0x87AF0064, 0xA46F000C, 0x87B80062, 0xA478000E, 0x87AA0060, 0xA46A0010,
	0x8FBF003C, 0x8FB00018, 0x8FB1001C, 0x8FB20020, 0x8FB30024, 0x8FB40028,
	0x8FB5002C, 0x8FB60030, 0x8FB70034, 0x8FBE0038, 0x03E00008, 0x27BD0068,
	0x27BDFFC8, 0xAFB50028, 0xAFB40024, 0xAFB30020, 0xAFB10018, 0x00C08825,
	0x00A09825, 0x27B40034, 0x27B50036, 0xAFBF002C, 0xAFB2001C, 0x00E09025,
	0xAFB00014, 0x02A03025, 0x0C033E61, 0x02802825, 0x10400003, 0x87AF0034,
	0x1000004B, 0x24020001, 0x864E0000, 0x24100001, 0x2A010040, 0x01CFC021,
	0xA6580000, 0x86590000, 0x2412000F, 0x10200041, 0xA6390000, 0x02602025,
	0x02802825, 0x0C033E61, 0x02A03025, 0x10400003, 0x87A80034, 0x1000003A,
	0x24020001, 0x1500001E, 0x83A30036, 0x83A30036, 0x1472000F, 0x246AFFFF,
	0x0460002F, 0xA3AA0036, 0x00105840, 0x022B6021, 0xA5800000, 0x83AF0036,
	0x26100001, 0x00106E00, 0x25F8FFFF, 0xA3B80036, 0x05E1FFF7, 0x000D8603,
	0x10000024, 0x2A010040, 0x2A010040, 0x10200023, 0x0010C840, 0x26100001,
	0x00104E00, 0x00098603, 0x2A010040, 0x02394021, 0x1420FFF9, 0xA5000000,
	0x1000001B, 0x00001025, 0x0003102A, 0x246CFFFF, 0x1040000C, 0xA3AC0036,
	0x00106840, 0x022D7021, 0xA5C00000, 0x83B90036, 0x26100001, 0x00107E00,
	0x0019102A, 0x2728FFFF, 0xA3A80036, 0x1440FFF6, 0x000F8603, 0x87A90034,
	0x00105040, 0x26100001, 0x00106600, 0x022A5821, 0x000C8603, 0xA5690000,
	0x2A010040, 0x5420FFC2, 0x02602025, 0x00001025, 0x8FBF002C, 0x8FB00014,
	0x8FB10018, 0x8FB2001C, 0x8FB30020, 0x8FB40024, 0x8FB50028, 0x03E00008,
	0x27BD0038, 0x27BDFFD8, 0xAFB00018, 0x00808025, 0xAFBF001C, 0xAFA5002C,
	0xAFA60030, 0x24040010, 0x0C033EB0, 0xA7A00024, 0x97A90024, 0x8FAA002C,
	0x00003025, 0x2408000F, 0x3407FFFF, 0x00067040, 0x020E7821, 0x95E40030,
	0x0106C023, 0x03021807, 0x10E40005, 0x00C02825, 0x3079FFFF, 0x0099082A,
	0x10200006, 0x3069FFFF, 0x24C60001, 0x30C500FF, 0x28A10010, 0x1420FFF1,
	0x00A03025, 0x28A10010, 0x14200003, 0x3C028013, 0x10000028, 0x24020001,
	0x02066021, 0x00067840, 0x918D0000, 0x020FC021, 0x97190010, 0x8E0C0050,
	0x01A97021, 0x01D95823, 0x016C6821, 0x91A40000, 0x8FB80030, 0x2442C388,
	0x00047903, 0xA30F0000, 0x90590000, 0x308E000F, 0x01C02025, 0x03255821,
	0x256CFFF1, 0xA04C0000, 0x11C00011, 0xA5400000, 0x0C033EB0, 0xA3AE0026,
	0x8FAA002C, 0x93A40026, 0x240F0001, 0xA5420000, 0x85450000, 0x248D001F,
	0x01AFC004, 0x00B8082A, 0x10200005, 0x240EFFFF, 0x008EC804, 0x00B95821,
	0x256C0001, 0xA54C0000, 0x00001025, 0x8FBF001C, 0x8FB00018, 0x27BD0028,
	0x03E00008, 0x00000000, 0x3C088013, 0x2508C388, 0x91050000, 0xAFA40000,
	0x308700FF, 0x000510C3, 0x304E00FF, 0x19C00029, 0x01C01025, 0x3C068013,
	0x3C0D8013, 0x3C0A8013, 0x3C098013, 0x2529C384, 0x254AC389, 0x25ADC38C,
	0x8CC6C380, 0x240C0001, 0x240B00FF, 0x8D240000, 0x91590000, 0x91050000,
	0x00867821, 0x91E30000, 0x24980001, 0x13200006, 0xAD380000, 0x14600004,
	0x03067021, 0x91C30000, 0x270F0001, 0xAD2F0000, 0x15630003, 0x00602025,
	0x10000002, 0xA14C0000, 0xA1400000, 0x8DB80000, 0x2442FFFF, 0x0018CA00,
	0xADB90000, 0x03247825, 0x305900FF, 0x24B8FFF8, 0x03201025, 0xADAF0000,
	0x1F20FFE4, 0xA1180000, 0x330500FF, 0x3C0D8013, 0x25ADC38C, 0x8DAE0000,
	0x00077823, 0x00A7C021, 0x00AE1804, 0x01E31806, 0xA1180000, 0x03E00008,
	0x3062FFFF,
};

// DmaMgr's request entry, where the calling thread still has the VROM
// address and size. The worker thread will do the actual DMA later.
static const unsigned int ootDmaRequest12[] = {
	0x27BDFFD0, 0xAFB00028, 0x00808025, 0xAFBF002C, 0xAFA50034, 0xAFA60038,
	0xAFA7003C, 0x3C028012, 0x8C421AF0, 0x50400013, 0x8FB90038, 0x8C430070,
	0x02002025, 0x8FA50034, 0x1060000D, 0x8FA60038, 0x8FAE0040, 0x8FAF0044,
	0x8FB80048, 0x8FA7003C, 0xAFAE0010, 0xAFAF0014, 0x0060F809, 0xAFB80018,
	0x50400004, 0x8FB90038, 0x10000012, 0x00001025, 0x8FB90038, 0x3C048001,
	0x24848A30, 0xAE190000, 0x8FA80034, 0x02002825, 0x24060001, 0xAE080004,
	0x8FA9003C, 0xAE000014, 0xAE090008, 0x8FAA0044, 0xAE0A0018, 0x8FAB0048,
	0x0C0007F4, 0xAE0B001C, 0x00001025, 0x8FBF002C, 0x8FB00028, 0x27BD0030,
	0x03E00008, 0x00000000,
};

static const HleHook hooks[] = {
	{0x635A2BFF, 0x8B022326, 0x8027F4E0, sm64Mio0Us,
	 sizeof(sm64Mio0Us) / sizeof(sm64Mio0Us[0]), HLE_MIO0, 0, 0},
	{0x693BA2AE, 0xB7F14E9F, 0x800013E4, ootYaz0Decompress12,
	 sizeof(ootYaz0Decompress12) / sizeof(ootYaz0Decompress12[0]), HLE_YAZ0, 0, 0},
	{0x693BA2AE, 0xB7F14E9F, 0x800CF5C0, ootJpegDecode12,
	 sizeof(ootJpegDecode12) / sizeof(ootJpegDecode12[0]), HLE_JPEG, 0x8012C380, 0},
	{0x693BA2AE, 0xB7F14E9F, 0x80000EB8, ootDmaRequest12,
	 sizeof(ootDmaRequest12) / sizeof(ootDmaRequest12[0]), HLE_DMA_HINT, 0x8000B780, 1510},
};

static const HleHook* activeHooks[sizeof(hooks) / sizeof(hooks[0])];
static unsigned int activeCount;

static unsigned int waits;

void rift64_hle_select(unsigned int crc1, unsigned int crc2)
{
	activeCount = 0;
	waits = 0;
	for (size_t i = 0; i < sizeof(hooks) / sizeof(hooks[0]); ++i)
		if (hooks[i].crc1 == crc1 && hooks[i].crc2 == crc2)
			activeHooks[activeCount++] = &hooks[i];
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

static bool code_matches(const HleHook* hook, unsigned int pc)
{
	const long offset = rdram_offset(pc);
	if (offset < 0 || (offset & 3) || hook->words > (RDRAM_BYTES - offset) / 4)
		return false;

	// RDRAM and the signatures are big-endian. Compare aligned words so
	// rechecking leaf functions does not cost more than the calls save.
	const unsigned long* guest = rdram + offset / 4;
	const unsigned int* expected = hook->code;
	unsigned int words = hook->words;
	for (; words >= 4; words -= 4, guest += 4, expected += 4)
	{
		const unsigned long difference = (guest[0] ^ expected[0]) | (guest[1] ^ expected[1]) |
		                                 (guest[2] ^ expected[2]) | (guest[3] ^ expected[3]);
		if (difference)
			return false;
	}
	while (words--)
		if (*guest++ != *expected++)
			return false;
	return true;
}

static const HleHook* matching_rom_hook(unsigned int pc)
{
	for (unsigned int i = 0; i < activeCount; ++i)
	{
		const HleHook* hook = activeHooks[i];
		if (pc == hook->entry && code_matches(hook, pc))
			return hook;
	}
	return NULL;
}

int rift64_hle_hooked(unsigned int pc, unsigned int instruction)
{
	return (instruction == libultraBzero[0] && code_matches(&bzeroHook, pc)) ||
	       matching_rom_hook(pc) != NULL;
}

static bool guest_word_register(unsigned int index)
{
	return reg[index] == (int32_t)reg[index];
}

static long guest_span(unsigned int index, unsigned int length)
{
	const long offset = guest_word_register(index) ? rdram_offset(reg[index]) : -1;
	return offset >= 0 && length <= RDRAM_BYTES - offset ? offset : -1;
}

static bool native_write_safe(unsigned int pc, unsigned int offset, unsigned int length)
{
	// The translated caller of this helper must survive until it returns.
	const unsigned int codePage = rdram_offset(pc) & ~0xfffu;
	return !length || offset + length <= codePage || offset >= codePage + 0x1000;
}

static unsigned int libultra_bzero(unsigned int pc)
{
	const unsigned int returnAddress = reg[31];
	if (!returnAddress || (returnAddress & 3) || !guest_word_register(5))
		return 0;
	const int32_t length = reg[5];
	if (length <= 0)
		return returnAddress;
	const long destination = guest_span(4, length);
	if (destination < 0 || !native_write_safe(pc, destination, length))
		return 0;
	memset(rdramb + destination, 0, length);
	dma_invalidate_ram_code(destination, length);
	return returnAddress;
}

// Only the header and groups near a cache boundary need a copy.
static bool yaz0_read_cached(unsigned char* write, unsigned int offset, unsigned int length)
{
	while (length)
	{
		unsigned int available;
		const unsigned char* bytes = ROMCache_cached_span(offset, length, &available);
		if (!bytes)
			return false;
		memcpy(write, bytes, available);
		write += available;
		offset += available;
		length -= available;
	}
	return true;
}

// One flag byte followed by up to eight 3-byte tokens. With that entire
// window in the span, the hot loop needs no per-token input checks.
#define YAZ0_GROUP_BYTES (1 + 8 * 3)

static inline const unsigned char* yaz0_group(const unsigned char* read, const unsigned char* readEnd,
                                             unsigned char** output, const unsigned char* finish)
{
	const unsigned int flags = *read++;
	unsigned char* write = *output;
	for (unsigned int mask = 0x80; mask && write < finish; mask >>= 1)
	{
		if (flags & mask)
		{
			if (readEnd && read == readEnd)
				goto invalid;
			*write++ = *read++;
			continue;
		}

		if (readEnd && readEnd - read < 2)
			goto invalid;
		const unsigned int distance = (((unsigned int)(read[0] & 0x0F) << 8) | read[1]) + 1;
		unsigned int length = read[0] >> 4;
		read += 2;
		if (length)
			length += 2;
		else
		{
			if (readEnd && read == readEnd)
				goto invalid;
			length = (unsigned int)*read++ + 0x12;
		}
		// The game copies from RDRAM before its output too; stay inside it.
		if (distance > (unsigned int)(write - rdramb) || length > (unsigned int)(finish - write))
			goto invalid;
		const unsigned char* from = write - distance;
		if (distance == 1 && length >= 8)
		{
			memset(write, *from, length);
			write += length;
		}
		else if (distance >= length && length >= 16)
		{
			memcpy(write, from, length);
			write += length;
		}
		else
		{
			while (length--)
				*write++ = *from++;  // byte by byte: the copy may overlap itself
		}
	}
	*output = write;
	return read;

invalid:
	*output = write;
	return NULL;
}

// Decodes the Yaz0 file at `romStart` (at most `compressedSize` bytes) into
// RDRAM at `destination`. Returns false, having written nothing, when the
// header or the bounds are wrong; a damaged stream found later stops the
// decode and the game's own decoder then redoes it from the start.
static bool yaz0_decompress(const HleHook* hook, unsigned int romStart,
                            unsigned int destination, unsigned int compressedSize)
{
	const long out = rdram_offset(destination);
	if (out < 0 || compressedSize < 16 || romStart >= (unsigned int)rom_length ||
	    compressedSize > (unsigned int)rom_length - romStart)
		return false;

	unsigned char header[16];
	if (!yaz0_read_cached(header, romStart, sizeof(header)) || memcmp(header, "Yaz0", 4) != 0)
		return false;
	const unsigned int size = ((unsigned int)header[4] << 24) | ((unsigned int)header[5] << 16) |
	                          ((unsigned int)header[6] << 8) | header[7];
	if (size > RDRAM_BYTES - (unsigned int)out)
		return false;
	// Never write over the decompressor being replaced (the game would not).
	const unsigned int entry = hook->entry & 0x1FFFFFFFu;
	if ((unsigned int)out < entry + hook->words * 4 && entry < (unsigned int)out + size)
		return false;

	unsigned char* const start = rdramb + out;
	unsigned char* const finish = start + size;
	unsigned char* write = start;
	unsigned int offset = romStart + sizeof(header);
	const unsigned int endOffset = romStart + compressedSize;
	while (write < finish && offset < endOffset)
	{
		unsigned int available;
		const unsigned int remaining = endOffset - offset;
		const unsigned char* span = ROMCache_cached_span(offset, remaining, &available);
		if (!span)
			break;
		if (available >= YAZ0_GROUP_BYTES)
		{
			const unsigned char* cursor = span;
			const unsigned char* lastGroup = span + available - YAZ0_GROUP_BYTES;
			do
				cursor = yaz0_group(cursor, NULL, &write, finish);
			while (cursor && cursor <= lastGroup && write < finish);
			if (!cursor)
				break;
			offset += cursor - span;
		}
		else
		{
			unsigned char tail[YAZ0_GROUP_BYTES];
			const unsigned int length = remaining < sizeof(tail) ? remaining : sizeof(tail);
			if (!yaz0_read_cached(tail, offset, length))
				break;
			const unsigned char* cursor = yaz0_group(tail, tail + length, &write, finish);
			if (!cursor)
				break;
			offset += cursor - tail;
		}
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

static unsigned int guest_word(const unsigned char* bytes)
{
	return (unsigned int)bytes[0] << 24 | (unsigned int)bytes[1] << 16 |
	       (unsigned int)bytes[2] << 8 | bytes[3];
}

typedef struct {
	unsigned int flags, pairs, literals;
} Mio0Streams;

static bool mio0_expand(Mio0Streams streams, unsigned int length, unsigned int literalEnd, unsigned char* output)
{
	const unsigned int pairStart = streams.pairs;
	const unsigned int literalStart = streams.literals;
	unsigned int produced = 0;
	while (produced < length)
	{
		if (pairStart - streams.flags < 4)
			return false;
		unsigned int layout = guest_word(rdramb + streams.flags);
		streams.flags += 4;
		for (unsigned int bits = 32; bits && produced < length; --bits, layout <<= 1)
		{
			if (layout & 0x80000000u)
			{
				if (streams.literals == literalEnd)
					return false;
				if (output)
					output[produced] = rdramb[streams.literals];
				++streams.literals;
				++produced;
			}
			else
			{
				if (literalStart - streams.pairs < 2)
					return false;
				const unsigned int token = (rdramb[streams.pairs] << 8) | rdramb[streams.pairs + 1];
				streams.pairs += 2;
				const unsigned int count = (token >> 12) + 3;
				const unsigned int distance = (token & 0xfff) + 1;
				if (distance > produced || count > length - produced)
					return false;
				if (output)
					for (unsigned int index = 0; index < count; ++index)
						output[produced + index] = output[produced + index - distance];
				produced += count;
			}
		}
	}
	return true;
}

static unsigned int sm64_mio0(unsigned int pc)
{
	const unsigned int returnAddress = reg[31];
	const long source = guest_span(4, 16);
	if (!returnAddress || (returnAddress & 3) || source < 0 || (source & 3))
		return 0;
	const unsigned char* header = rdramb + source;
	if (guest_word(header) != 0x4d494f30)
		return 0;
	const unsigned int length = guest_word(header + 4);
	const unsigned int pairs = guest_word(header + 8);
	const unsigned int literals = guest_word(header + 12);
	const long destination = guest_span(5, length);
	if (!length || pairs < 16 || (pairs & 1) || pairs > literals ||
	    literals > RDRAM_BYTES - source || destination < 0 ||
	    !native_write_safe(pc, destination, length))
		return 0;

	// The game places the packed streams and the output in separate buffers.
	// Bound the literal stream by the output when it lies above the header.
	unsigned int literalEnd = RDRAM_BYTES;
	if (destination >= source + literals)
		literalEnd = destination;
	else if (destination + length > source)
		return 0;
	const Mio0Streams streams = {source + 16, source + pairs, source + literals};
	if (!mio0_expand(streams, length, literalEnd, NULL))
		return 0;
	// Validate before writing, so a rejected stream leaves the original input intact.
	mio0_expand(streams, length, literalEnd, rdramb + destination);
	dma_invalidate_ram_code(destination, length);
	return returnAddress;
}

static void prefetch_compressed_request(const HleHook* hook)
{
	const unsigned int requested = reg[6];
	const unsigned int count = reg[7];
	const long table = rdram_offset(hook->dataAddress);
	if (!count || table < 0 || hook->dataCount > (RDRAM_BYTES - table) / 16)
		return;

	// The ROM's file table is sorted by virtual start. Only hint exact,
	// compressed files; the guest still validates and sends the request.
	unsigned int first = 0;
	unsigned int end = hook->dataCount;
	while (first < end)
	{
		const unsigned int middle = first + (end - first) / 2;
		const unsigned char* entry = rdramb + table + middle * 16;
		const unsigned int virtualStart = guest_word(entry);
		if (requested < virtualStart)
			end = middle;
		else if (requested > virtualStart)
			first = middle + 1;
		else
		{
			const unsigned int virtualEnd = guest_word(entry + 4);
			const unsigned int romStart = guest_word(entry + 8);
			const unsigned int romEnd = guest_word(entry + 12);
			if (virtualEnd > virtualStart && virtualEnd - virtualStart == count &&
			    romEnd > romStart && romEnd <= (unsigned int)rom_length &&
			    romEnd - romStart <= HLE_MAX_COMPRESSED)
				ROMCache_prefetch_range(romStart, romEnd - romStart);
			return;
		}
	}
}

unsigned int rift64_hle_call(unsigned int pc)
{
	if (dma_pi_transfer_pending())
		return 0;
	const HleHook* hook = matching_rom_hook(pc);
	if (!hook)
		return code_matches(&bzeroHook, pc) ? libultra_bzero(pc) : 0;
	if (hook->action == HLE_MIO0)
		return sm64_mio0(pc);
	if (hook->action == HLE_JPEG)
		return rift64_jpeg_call(hook->dataAddress, pc, hook->words * 4);
	if (hook->action == HLE_DMA_HINT)
	{
		prefetch_compressed_request(hook);
		return 0;
	}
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
		// Let a range finish in the remaining idle time before advancing
		// the guest to another event and retrying the whole call.
		ROMCache_yield_range(dyna_next_event_budget());
		if (!ROMCache_range_ready(romStart, compressedSize))
		{
			if (++waits <= HLE_MAX_WAITS && dyna_wait_for_next_event())
				return pc;
			waits = 0;
			return 0;
		}
	}
	waits = 0;
#ifdef RIFT64_PROFILE
	rift64_sample_stage = 1;  // the PC sampler in main/timers.c
#endif
	const bool decoded = yaz0_decompress(hook, romStart, destination, compressedSize);
#ifdef RIFT64_PROFILE
	rift64_sample_stage = 0;
#endif
	if (!decoded)
		return 0;
	return returnAddress;
}

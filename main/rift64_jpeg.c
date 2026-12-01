// SPDX-FileCopyrightText: 2026 RiftWii contributors
// SPDX-License-Identifier: GPL-2.0-or-later
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "rift64_jpeg.h"
#include "../gc_memory/dma.h"
#include "../gc_memory/memory.h"
#include "../r4300/r4300.h"

#ifdef USE_EXPANSION
#define RDRAM_BYTES 0x800000u
#else
#define RDRAM_BYTES 0x400000u
#endif

#define JPEG_BLOCK_BYTES (64 * 2)
#define JPEG_MAX_MCUS 8
#define JPEG_GLOBAL_BYTES 16
#define JPEG_STATE_BYTES 18

typedef struct {
	const uint8_t* start;
	unsigned int size;
} GuestRange;

typedef struct {
	const uint8_t* bytes;
	const uint8_t* symbols;
} HuffmanTable;

typedef struct {
	const uint8_t* image;
	unsigned int cursor, end, consumed;
	uint32_t word;
	bool stuffed;
} EntropyReader;

// Stage a batch before touching guest memory. This also lets the original
// decoder handle invalid streams with its own exact error side effects.
static uint8_t coefficients[JPEG_MAX_MCUS * 6 * JPEG_BLOCK_BYTES];

static uint8_t* guest_bytes(uint32_t address, unsigned int length, unsigned int alignment)
{
	const unsigned int offset = address & 0x1FFFFFFFu;
	if (address < 0x80000000u || address >= 0xC0000000u ||
	    (address & (alignment - 1)) || offset >= RDRAM_BYTES || length > RDRAM_BYTES - offset)
		return NULL;
	return rdramb + offset;
}

static bool overlaps(GuestRange first, GuestRange second)
{
	return first.size && second.size && first.start < second.start + second.size &&
	       second.start < first.start + first.size;
}

static unsigned int get_half(const uint8_t* bytes)
{
	return (unsigned int)bytes[0] << 8 | bytes[1];
}

static uint32_t get_word(const uint8_t* bytes)
{
	return (uint32_t)get_half(bytes) << 16 | get_half(bytes + 2);
}

static void put_half(uint8_t* bytes, unsigned int value)
{
	bytes[0] = value >> 8;
	bytes[1] = value;
}

static void put_word(uint8_t* bytes, uint32_t value)
{
	put_half(bytes, value >> 16);
	put_half(bytes + 2, value);
}

// Refill at exactly the guest's byte boundary, including its 16-bit
// Huffman lookahead. An eager refill would change the saved raw byte index.
static bool peek_entropy(EntropyReader* reader, uint32_t* bits)
{
	while (reader->consumed >= 8)
	{
		if (reader->cursor >= reader->end)
			return false;
		uint8_t byte = reader->image[reader->cursor++];
		if (reader->stuffed && byte == 0)
		{
			if (reader->cursor >= reader->end)
				return false;
			byte = reader->image[reader->cursor++];
		}
		reader->stuffed = byte == 0xFF;
		reader->word = (reader->word << 8) | byte;
		reader->consumed -= 8;
	}
	*bits = reader->word << reader->consumed;
	return true;
}

static bool decode_symbol(EntropyReader* reader, const HuffmanTable* table,
                          unsigned int* zeros, int* coefficient)
{
	uint32_t bits;
	if (!peek_entropy(reader, &bits))
		return false;

	for (unsigned int length = 1; length <= 16; ++length)
	{
		const unsigned int index = length - 1;
		const unsigned int last = get_half(table->bytes + 0x30 + 2 * index);
		const unsigned int prefix = bits >> (32 - length);
		if (last == 0xFFFF || prefix > last)
			continue;
		const unsigned int symbolIndex = table->bytes[index] + prefix -
		                                 get_half(table->bytes + 0x10 + 2 * index);
		if (symbolIndex >= 256)
			return false;
		const unsigned int symbol = table->symbols[symbolIndex];
		const unsigned int width = symbol & 15;
		*zeros = symbol >> 4;
		*coefficient = 0;
		reader->consumed += length;
		if (width)
		{
			if (!peek_entropy(reader, &bits))
				return false;
			const int magnitude = (int)(bits >> (32 - width));
			const int threshold = 1 << (width - 1);
			*coefficient = magnitude < threshold ? magnitude + 1 - 2 * threshold : magnitude;
			reader->consumed += width;
		}
		return true;
	}
	return false;
}

static bool decode_block(EntropyReader* reader, const HuffmanTable* tables,
                         uint8_t* output, unsigned int* predictor)
{
	unsigned int zeros;
	int coefficient;
	if (!decode_symbol(reader, tables, &zeros, &coefficient))
		return false;
	*predictor = (*predictor + coefficient) & 0xFFFF;
	put_half(output, *predictor);

	unsigned int slot = 1;
	while (slot < 64)
	{
		if (!decode_symbol(reader, tables + 1, &zeros, &coefficient))
			return false;
		if (!coefficient && zeros != 15)
		{
			memset(output + 2 * slot, 0, 2 * (64 - slot));
			return true;
		}
		// A zero run may not spill out of the block in the native path.
		if (zeros >= 64 - slot)
			return false;
		memset(output + 2 * slot, 0, 2 * zeros);
		slot += zeros;
		put_half(output + 2 * slot++, coefficient);
	}
	return true;
}

static bool compatible_read(GuestRange range, const GuestRange* writes, unsigned int count)
{
	for (unsigned int index = 0; index < count; ++index)
		if (overlaps(range, writes[index]))
			return false;
	return true;
}

unsigned int rift64_jpeg_call(unsigned int globalsAddress, unsigned int codeAddress, unsigned int codeSize)
{
	const uint32_t returnAddress = reg[31];
	const uint32_t stackAddress = reg[29];
	const unsigned int count = (uint32_t)reg[6];
	const bool following = (uint8_t)reg[7] != 0;
	if (!returnAddress || count > JPEG_MAX_MCUS || stackAddress > UINT32_MAX - 0x10)
		return 0;

	// The original nested calls use 0xc8 bytes below the incoming stack
	// pointer and the argument slots below its fifth argument.
	const uint8_t* stack = guest_bytes(stackAddress - 0xC8, 0xDC, 4);
	const uint8_t* decoder = guest_bytes(reg[4], 0x18, 4);
	uint8_t* globals = guest_bytes(globalsAddress, JPEG_GLOBAL_BYTES, 4);
	const uint8_t* code = guest_bytes(codeAddress, codeSize, 4);
	if (!stack || !decoder || !globals || !code)
		return 0;

	const unsigned int luma = decoder[4] == 0 ? 2 : 4;
	const unsigned int blockBytes = (luma + 2) * JPEG_BLOCK_BYTES;
	// In that mode the game leaves 0x80 halfwords (two blocks) free after
	// each MCU: it adds twice the 0x80 it keeps on the stack.
	const unsigned int stride = blockBytes + (luma == 4 && decoder[5] == 1 ? 2 * JPEG_BLOCK_BYTES : 0);
	const unsigned int outputSize = count ? (count - 1) * stride + blockBytes : 0;
	uint8_t* output = guest_bytes(reg[5], outputSize, 2);
	uint8_t* state = guest_bytes(get_word(stack + 0xD8), JPEG_STATE_BYTES, 4);
	const uint32_t imageAddress = get_word(decoder);
	const uint8_t* image = guest_bytes(imageAddress, 1, 1);
	if (!output || !state || !image)
		return 0;

	const GuestRange writes[] = {
		{stack, 0xD8}, {globals, JPEG_GLOBAL_BYTES}, {state, JPEG_STATE_BYTES}, {output, outputSize},
	};
	const unsigned int writeCount = sizeof(writes) / sizeof(writes[0]);
	if (!compatible_read((GuestRange){code, codeSize}, writes, writeCount) ||
	    !compatible_read((GuestRange){decoder, 0x18}, writes, writeCount))
		return 0;
	for (unsigned int index = 1; index < writeCount; ++index)
		if (!compatible_read(writes[index], writes, index))
			return 0;

	HuffmanTable tables[4];
	for (unsigned int index = 0; count && index < 4; ++index)
	{
		const uint8_t* bytes = guest_bytes(get_word(decoder + 8 + 4 * index), 0x54, 4);
		if (!bytes || !compatible_read((GuestRange){bytes, 0x54}, writes, writeCount))
			return 0;
		const uint8_t* symbols = guest_bytes(get_word(bytes + 0x50), 256, 1);
		if (!symbols || !compatible_read((GuestRange){symbols, 256}, writes, writeCount))
			return 0;
		tables[index] = (HuffmanTable){bytes, symbols};
	}

	EntropyReader reader = { .image = image, .end = RDRAM_BYTES - (image - rdramb), .consumed = 32 };
	unsigned int predictors[3] = {0};
	if (following)
	{
		reader.cursor = get_word(state);
		reader.consumed = state[4];
		reader.stuffed = state[5] != 0;
		reader.word = get_word(state + 8);
		for (unsigned int index = 0; index < 3; ++index)
			predictors[index] = get_half(state + 12 + 2 * index);
		if (reader.cursor > reader.end || reader.consumed > 32 || state[5] > 1)
			return 0;
	}

	const unsigned int initialCursor = reader.cursor;
	for (unsigned int mcu = 0; mcu < count; ++mcu)
	{
		for (unsigned int block = 0; block < luma + 2; ++block)
		{
			const unsigned int channel = block < luma ? 0 : block - luma + 1;
			uint8_t* destination = coefficients + mcu * blockBytes + block * JPEG_BLOCK_BYTES;
			if (!decode_block(&reader, tables + (channel ? 2 : 0), destination, &predictors[channel]))
				return 0;
		}
	}
	if (!compatible_read((GuestRange){image + initialCursor, reader.cursor - initialCursor}, writes, writeCount))
		return 0;

	for (unsigned int mcu = 0; mcu < count; ++mcu)
	{
		uint8_t* destination = output + mcu * stride;
		memcpy(destination, coefficients + mcu * blockBytes, blockBytes);
		dma_invalidate_ram_code(destination - rdramb, blockBytes);
	}
	put_word(globals, imageAddress);
	put_word(globals + 4, reader.cursor);
	globals[8] = reader.consumed;
	globals[9] = reader.stuffed;
	put_word(globals + 12, reader.word);
	put_word(state, reader.cursor);
	state[4] = reader.consumed;
	state[5] = reader.stuffed;
	put_word(state + 8, reader.word);
	for (unsigned int index = 0; index < 3; ++index)
		put_half(state + 12 + 2 * index, predictors[index]);
	dma_invalidate_ram_code(globals - rdramb, JPEG_GLOBAL_BYTES);
	dma_invalidate_ram_code(state - rdramb, JPEG_STATE_BYTES);
	reg[2] = 0;
	return returnAddress;
}

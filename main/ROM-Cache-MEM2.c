/**
 * Wii64 - ROM-Cache-MEM2.c (Wii ROM Cache)
 * Copyright (C) 2007, 2008, 2009 Mike Slegeir
 * Copyright (C) 2007, 2008, 2009 emu_kidid
 * 
 * This is how the ROM should be accessed, this way the ROM doesn't waste RAM
 *
 * Wii64 homepage: http://www.emulatemii.com
 * email address: tehpola@gmail.com
 *                emukidid@gmail.com
 *
 *
 * This program is free software; you can redistribute it and/
 * or modify it under the terms of the GNU General Public Li-
 * cence as published by the Free Software Foundation; either
 * version 2 of the Licence, or any later version.
 *
 * This program is distributed in the hope that it will be use-
 * ful, but WITHOUT ANY WARRANTY; without even the implied war-
 * ranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public Licence for more details.
 *
**/

#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <ogc/system.h>
#include <ogc/video.h>
#include "../gc_memory/MEM2.h"
#include "ROM-Cache.h"
#include "rom.h"
#include "gczip.h"
#include "wii_vm.h"

void LoadingBar_showBar(float percent, const char* string);

static char* ROMCache = ROMCACHE_LO;
static unsigned int ROMCacheSize = ROMCACHE_SIZE;
static bool ROMUsesVM;

void ROMCache_init(fileBrowser_file* file)
{
	(void)file;
	switch (SYS_GetPhysicalMem2Size()) {
		default:
			ROMCache = ROMCACHE_LO;
			ROMCacheSize = ROMCACHE_SIZE;
			break;
		case 128*MB:
			switch (SYS_GetSimulatedMem2Size()) {
				case 128*MB:
					ROMCache = ROMCACHE_128MB_LO;
					ROMCacheSize = ROMCACHE_128MB_SIZE;
					break;
				case 64*MB:
					ROMCache = ROMCACHE_64_128MB_LO;
					ROMCacheSize = ROMCACHE_64_128MB_SIZE;
					break;
				default:
					ROMCache = ROMCACHE_LO;
					ROMCacheSize = ROMCACHE_SIZE;
					break;
			}
			break;
		case 256*MB:
			switch (SYS_GetSimulatedMem2Size()) {
				case 256*MB:
					ROMCache = ROMCACHE_256MB_LO;
					ROMCacheSize = ROMCACHE_256MB_SIZE;
					break;
				case 128*MB:
					ROMCache = ROMCACHE_128_256MB_LO;
					ROMCacheSize = ROMCACHE_128_256MB_SIZE;
					break;
				case 64*MB:
					ROMCache = ROMCACHE_64_256MB_LO;
					ROMCacheSize = ROMCACHE_64_256MB_SIZE;
					break;
				default:
					ROMCache = ROMCACHE_LO;
					ROMCacheSize = ROMCACHE_SIZE;
					break;
			}
			break;
	}
}

void ROMCache_deinit()
{
	// A failed VM_Init leaves no mapping for VM_Deinit to release.
	if (ROMUsesVM)
	{
		VM_Deinit();
		ROMUsesVM = false;
		ROMCache = NULL;
	}
}

void* ROMCache_pointer(u32 rom_offset)
{
	return ROMCache + rom_offset;
}

void ROMCache_read(u8* ram_dest, u32 rom_offset, u32 length)
{
	memcpy(ram_dest, ROMCache + rom_offset, length);
}

void ROMCache_write(u8* ram_src, u32 rom_offset, u32 length)
{
	memcpy(ROMCache + rom_offset, ram_src, length);
}

static int normalize_rom_bytes(u32 loaded, u32* normalized)
{
	if (loaded < sizeof(u32))
		return 0;

	if (*normalized == 0)
	{
		if (init_byte_swap(*(u32*)ROMCache) == BYTE_SWAP_BAD)
			return ROM_CACHE_INVALID_ROM;

		// Mupen64Plus's ROM loader checks the alignment required by each dump format.
		if ((rom_byte_swap == BYTE_SWAP_BYTE && (rom_length & 1)) ||
		    (rom_byte_swap == BYTE_SWAP_HALF && (rom_length & 3)))
			return ROM_CACHE_INVALID_ROM;
	}

	// Leave a partial word alone until the next read completes it. A v64 tail can be a halfword.
	u32 complete = loaded & ~3u;
	if (loaded == (u32)rom_length && rom_byte_swap == BYTE_SWAP_BYTE)
		complete = loaded;

	byte_swap(ROMCache + *normalized, complete - *normalized);
	*normalized = complete;
	return 0;
}

static int load_rom_data(fileBrowser_file* file, u32 inputSize, bool compressed)
{
	const char* message = ROMUsesVM ? "Loading ROM partially into MEM2" : "Loading ROM fully into MEM2";
	// libogc2's SD driver requires a DMA address. Page the data in from a real buffer.
	unsigned char input[8 * KB] __attribute__((aligned(32)));
	const bool useInputBuffer = compressed || ROMUsesVM;
	const u32 chunkSize = compressed ? ZIPCHUNK : (ROMUsesVM ? sizeof(input) : 32 * KB);
	u32 loaded = 0;
	u32 normalized = 0;
	u32 lastRetrace = 0;
	bool finished = !compressed;

	while (inputSize > 0)
	{
		// Raw reads stop at the ROM length. Inflate is separately bounded by the remaining output.
		const u32 requested = inputSize < chunkSize ? inputSize : chunkSize;
		void* destination = useInputBuffer ? (void*)input : ROMCache + loaded;
		const int bytes = romFile_readFile(file, destination, requested);
		if (bytes <= 0 || (u32)bytes > requested)
			return ROM_CACHE_ERROR_READ;

		inputSize -= bytes;
		int produced = bytes;
		if (compressed)
		{
			produced = inflate_chunk(ROMCache + loaded, rom_length - loaded, input, bytes, &finished);
			if (produced < 0 || (finished && inputSize != 0))
				return ROM_CACHE_ERROR_READ;
		}
		else if (ROMUsesVM)
		{
			memcpy(ROMCache + loaded, input, bytes);
		}
		loaded += produced;

		const int result = normalize_rom_bytes(loaded, &normalized);
		if (result != 0)
			return result;

		const u32 retrace = VIDEO_GetRetraceCount();
		if (retrace - lastRetrace > 2)
		{
			LoadingBar_showBar((float)loaded / rom_length, message);
			lastRetrace = retrace;
		}
	}

	return finished && loaded == (u32)rom_length ? 0 : ROM_CACHE_ERROR_READ;
}

static int load_rom(fileBrowser_file* file)
{
	PKZIPHEADER pkzip;
	if (romFile_seekFile(file, 0, FILE_BROWSER_SEEK_SET) < 0)
		return ROM_CACHE_ERROR_READ;
	if (file->size < sizeof(pkzip))
		return ROM_CACHE_INVALID_ROM;
	if (romFile_readFile(file, &pkzip, sizeof(pkzip)) != sizeof(pkzip))
		return ROM_CACHE_ERROR_READ;

	const bool compressed = pkzip.zipid == PKZIPID;
	u32 payloadOffset = 0;
	u32 inputSize = file->size;
	u32 outputSize = file->size;
	if (compressed)
	{
		// This loader handles the first deflated ZIP entry with sizes in its local header.
		const u16 flags = bswap16(pkzip.zipflags);
		if (bswap16(pkzip.compressionMethod) != 8 || (flags & 9) != 0)
			return ROM_CACHE_INVALID_ROM;

		payloadOffset = sizeof(pkzip) + bswap16(pkzip.filenameLength) + bswap16(pkzip.extraDataLength);
		inputSize = bswap32(pkzip.compressedSize);
		outputSize = bswap32(pkzip.uncompressedSize);
		if (payloadOffset > file->size || inputSize > file->size - payloadOffset)
			return ROM_CACHE_ERROR_READ;
	}

	// Boot uses the first 4 KiB, including IPL3. Keep the size representable as rom_length.
	if (outputSize < 4 * KB || outputSize > INT_MAX)
		return ROM_CACHE_INVALID_ROM;
	rom_length = outputSize;

	if (romFile_seekFile(file, payloadOffset, FILE_BROWSER_SEEK_SET) < 0)
		return ROM_CACHE_ERROR_READ;

	if (outputSize > ROMCacheSize)
	{
		void* mapping = VM_Init(outputSize, ROMCACHE_SIZE);
		if (mapping == NULL)
			return ROM_CACHE_ERROR_READ;
		ROMCache = mapping;
		ROMUsesVM = true;
	}

	if (compressed && inflate_init() != 0)
		return ROM_CACHE_ERROR_READ;
	const int result = load_rom_data(file, inputSize, compressed);
	if (compressed)
		inflate_close();
	return result;
}

int ROMCache_load(fileBrowser_file* file)
{
	const int result = load_rom(file);
	if (result != 0)
		romFile_deinit(file);
	return result;
}

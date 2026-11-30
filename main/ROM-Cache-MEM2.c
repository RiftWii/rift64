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
#include <ogc/lwp_watchdog.h>
#include "../gc_memory/MEM2.h"
#include "ROM-Cache.h"
#include "rift64_profile.h"
#include "rom.h"
#include "gczip.h"
#include "wii_vm.h"
#ifdef RIFT64
#include "../fileBrowser/fileBrowser-libfat.h"
#include "../fileBrowser/fileBrowser-DVD.h"
#endif

void LoadingBar_showBar(float percent, const char* string);

static char* ROMCache = ROMCACHE_LO;
static unsigned int ROMCacheSize = ROMCACHE_SIZE;
static bool ROMUsesVM;

#ifdef RIFT64
// 64 KiB pages are a multiple of the FAT sector and libogc2 DMA alignment.
// Wii64's ARAM cache also keeps a resident set. Here FAT owns the backing
// file and the page directory gives consecutive CPU reads constant-time hits.
#define ROM_PAGE_SIZE (64 * KB)
#define ROM_PAGE_COUNT (ROMCACHE_SIZE / ROM_PAGE_SIZE)
#define ROM_PAGE_DIRECTORY_SIZE (INT_MAX / ROM_PAGE_SIZE + 1)

#define ROM_CURSOR_COUNT 4
static struct
{
	FILE* file;
	u32 offset;
} ROMCursors[ROM_CURSOR_COUNT];
static u16 ROMPageDirectory[ROM_PAGE_DIRECTORY_SIZE];
static struct
{
	u32 page;
	u64 used;
} ROMPages[ROM_PAGE_COUNT];
static u64 ROMPageClock;
static bool streamReadFailed;

// Read-ahead (ROMCache_prefetch). Pages that follow a demanded read wait in
// a small ring; when it is empty, never-used slots are filled with the
// pages after the last read. It has its own handle so the demand cursors
// keep their positions (a backward seek walks the FAT chain from the start).
#define ROM_HINT_COUNT 16
#define ROM_HINT_PAGES 4
static u32 ROMHints[ROM_HINT_COUNT];
static u32 ROMHintStart, ROMHintCount;
static u32 ROMSweepPage;
static u32 ROMUnusedSlots;
static FILE* ROMPrefetchFile;
static u32 ROMPrefetchOffset;
static u64 ROMPageReadTicks;
extern int stop;

bool ROMCache_take_read_error(void)
{
	const bool failed = streamReadFailed;
	streamReadFailed = false;
	return failed;
}

static bool read_rom_stream(u32 start, void* destination, u32 length)
{
	// A forward seek can reuse libfat's current cluster. A backward seek
	// starts walking from the beginning of the FAT chain.
	u32 closest = ROM_CURSOR_COUNT;
	u32 rewind = 0;
	for (u32 i = 0; i < ROM_CURSOR_COUNT && ROMCursors[i].file; ++i)
	{
		if (ROMCursors[i].offset < ROMCursors[rewind].offset)
			rewind = i;
		if (ROMCursors[i].offset <= start &&
		    (closest == ROM_CURSOR_COUNT || ROMCursors[i].offset > ROMCursors[closest].offset))
			closest = i;
	}

	const u32 index = closest == ROM_CURSOR_COUNT ? rewind : closest;
	FILE* stream = ROMCursors[index].file;
	clearerr(stream);
	if ((ROMCursors[index].offset != start && fseek(stream, start, SEEK_SET) != 0) ||
	    fread(destination, 1, length, stream) != length)
	{
		ROMCursors[index].offset = UINT32_MAX;
		return false;
	}
	ROMCursors[index].offset = start + length;
	return true;
}

static void queue_hint(u32 page)
{
	if ((u64)page * ROM_PAGE_SIZE >= (u32)rom_length || ROMPageDirectory[page])
		return;
	if (ROMHintCount == ROM_HINT_COUNT)
	{
		// Drop the oldest hint: the game has moved on from it.
		ROMHintStart = (ROMHintStart + 1) % ROM_HINT_COUNT;
		--ROMHintCount;
	}
	ROMHints[(ROMHintStart + ROMHintCount) % ROM_HINT_COUNT] = page;
	++ROMHintCount;
}

// Returns the first slot of the least recently used run of `pages` slots.
static u32 choose_victim(u32 pages)
{
	// Score a run by its newest slot. Skip shifted candidates that still
	// contain that slot, and stop at the first entirely unused run.
	u32 victim = 0;
	u64 oldest = UINT64_MAX;
	for (u32 slot = 0; slot + pages <= ROM_PAGE_COUNT; )
	{
		u32 newest = slot;
		for (u32 next = slot + 1; next < slot + pages; ++next)
		{
			if (ROMPages[next].used >= ROMPages[newest].used)
				newest = next;
		}
		if (ROMPages[newest].used < oldest)
		{
			victim = slot;
			oldest = ROMPages[newest].used;
			if (!oldest)
				break;
		}
		slot = newest + 1;
	}

	return victim;
}

// Reads `pages` pages starting at `page` into the slots from `victim`.
static bool load_pages(u32 page, u32 pages, u32 victim, FILE* prefetch)
{
	const u32 start = page * ROM_PAGE_SIZE;
	const u32 remaining = (u32)rom_length - start;
	const u32 capacity = pages * ROM_PAGE_SIZE;
	const u32 length = remaining < capacity ? remaining : capacity;
	char* destination = ROMCache + victim * ROM_PAGE_SIZE;
	for (u32 i = 0; i < pages; ++i)
	{
		if (ROMPages[victim + i].used)
			ROMPageDirectory[ROMPages[victim + i].page] = 0;
		else if (ROMUnusedSlots)
			--ROMUnusedSlots;
		ROMPages[victim + i].used = 0;
	}

	bool read;
	if (prefetch)
	{
		clearerr(prefetch);
		read = (ROMPrefetchOffset == start || fseek(prefetch, start, SEEK_SET) == 0) &&
		       fread(destination, 1, length, prefetch) == length;
		ROMPrefetchOffset = read ? start + length : UINT32_MAX;
	}
	else
	{
		read = read_rom_stream(start, destination, length);
	}
	if (!read)
		return false;
	byte_swap(destination, length);

	for (u32 i = 0; i < pages; ++i)
	{
		ROMPages[victim + i].page = page + i;
		ROMPages[victim + i].used = ++ROMPageClock;
		ROMPageDirectory[page + i] = victim + i + 1;
	}
	return true;
}

// Coalesce up to four demanded pages into one FAT read. Use a contiguous
// run of slots so libfat can read directly into MEM2 without a bounce buffer.
static char* rom_page(u32 offset, u32 end)
{
	const u32 page = offset / ROM_PAGE_SIZE;
	const u32 slotPlusOne = ROMPageDirectory[page];
	if (slotPlusOne != 0)
	{
		ROMPages[slotPlusOne - 1].used = ++ROMPageClock;
		return ROMCache + (slotPlusOne - 1) * ROM_PAGE_SIZE;
	}

	RIFT_PROFILE_BEGIN(missStart);
	u32 pages = 1;
	while (pages < 4 && (page + pages) * ROM_PAGE_SIZE < end &&
	       !ROMPageDirectory[page + pages])
		++pages;

	const u32 victim = choose_victim(pages);
	const bool loaded = load_pages(page, pages, victim, NULL);
	RIFT_PROFILE_END(RIFT_ROM_MISS, missStart);
	if (!loaded)
		return NULL;

	// Games read files front to back: queue what follows for idle time.
	for (u32 i = 0; i < ROM_HINT_PAGES; ++i)
		queue_hint(page + pages + i);
	ROMSweepPage = page + pages;
	return ROMCache + victim * ROM_PAGE_SIZE;
}

static bool next_prefetch_page(u32* page)
{
	while (ROMHintCount)
	{
		const u32 hint = ROMHints[ROMHintStart];
		ROMHintStart = (ROMHintStart + 1) % ROM_HINT_COUNT;
		--ROMHintCount;
		if (!ROMPageDirectory[hint])
		{
			*page = hint;
			return true;
		}
	}

	// Only fill slots nothing has used yet: never evict for a guess.
	if (!ROMUnusedSlots)
		return false;
	const u32 pageCount = ((u32)rom_length + ROM_PAGE_SIZE - 1) / ROM_PAGE_SIZE;
	for (u32 step = 0; step < pageCount; ++step)
	{
		const u32 candidate = (ROMSweepPage + step) % pageCount;
		if (!ROMPageDirectory[candidate])
		{
			ROMSweepPage = candidate + 1;
			*page = candidate;
			return true;
		}
	}
	return false;
}

void ROMCache_prefetch(u64 deadline)
{
	if (!ROMPrefetchFile)
		return;
	// Start a page only while an average read and a millisecond to spare
	// still fit before the deadline, so the read-ahead uses idle time.
	for (;;)
	{
		const u64 now = gettime();
		if (now >= deadline || deadline - now < ROMPageReadTicks + millisecs_to_ticks(1))
			return;
		u32 page;
		if (!next_prefetch_page(&page))
			return;
		const bool fresh = ROMUnusedSlots != 0;
		const u32 victim = choose_victim(1);
		if (!load_pages(page, 1, victim, ROMPrefetchFile))
		{
			// Leave errors to the demand path, which reports them.
			fclose(ROMPrefetchFile);
			ROMPrefetchFile = NULL;
			return;
		}
		if (!fresh)
		{
			// A guessed page must not push out pages the game uses: make it
			// the next one to go unless the game asks for it first.
			ROMPages[victim].used = 1;
		}
		const u64 took = gettime() - now;
		// Running average, weighted to the latest read.
		ROMPageReadTicks = (ROMPageReadTicks * 3 + took) / 4;
		RIFT_PROFILE_COUNT(RIFT_ROM_PREFETCH);
	}
}

static void report_stream_read_error(void)
{
	streamReadFailed = true;
	stop = 1;
}
#endif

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
#ifdef RIFT64
	for (u32 i = 0; i < ROM_CURSOR_COUNT && ROMCursors[i].file; ++i)
	{
		fclose(ROMCursors[i].file);
		ROMCursors[i].file = NULL;
	}
	streamReadFailed = false;
	if (ROMPrefetchFile)
	{
		fclose(ROMPrefetchFile);
		ROMPrefetchFile = NULL;
	}
	ROMHintCount = 0;
#endif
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
#ifdef RIFT64
	// A caller uses this pointer immediately. Compilation takes its own snapshot.
	if (rom_offset >= (u32)rom_length || (u32)rom_length - rom_offset < sizeof(u32))
		return NULL;
	if (ROMCursors[0].file)
	{
		char* page = rom_page(rom_offset, rom_offset + 1);
		if (!page)
		{
			report_stream_read_error();
			return NULL;
		}
		return page + rom_offset % ROM_PAGE_SIZE;
	}
#endif
	return ROMCache + rom_offset;
}

void ROMCache_read(u8* ram_dest, u32 rom_offset, u32 length)
{
#ifdef RIFT64
	u32 available = rom_offset < (u32)rom_length ? (u32)rom_length - rom_offset : 0;
	if (available < length)
	{
		memset(ram_dest + available, 0, length - available);
		length = available;
	}

	if (ROMCursors[0].file)
	{
		// The emulator executes PI transfers synchronously. The next lookup
		// starts after the current page's bytes have reached RDRAM.
		while (length)
		{
			const char* page = rom_page(rom_offset, rom_offset + length);
			if (!page)
			{
				memset(ram_dest, 0, length);
				report_stream_read_error();
				return;
			}
			const u32 pageOffset = rom_offset % ROM_PAGE_SIZE;
			const u32 space = ROM_PAGE_SIZE - pageOffset;
			const u32 count = length < space ? length : space;
			memcpy(ram_dest, page + pageOffset, count);
			ram_dest += count;
			rom_offset += count;
			length -= count;
		}
		return;
	}
	if (!length)
		return;
#endif
	memcpy(ram_dest, ROMCache + rom_offset, length);
}

#ifdef RIFT64
void* ROMCache_code(u32 rom_offset)
{
	if (!ROMCursors[0].file && rom_offset < (u32)rom_length &&
	    (u32)rom_length - rom_offset >= 4096)
		return ROMCache + rom_offset;

	if (rom_offset >= (u32)rom_length)
		return NULL;

	// PPC compilation can visit other memory handlers. It owns this block
	// until recompile_block returns, even if they evict the original page.
	static u8 instructions[4096] __attribute__((aligned(32)));
	ROMCache_read(instructions, rom_offset, sizeof(instructions));
	return streamReadFailed ? NULL : instructions;
}
#endif

void ROMCache_write(u8* ram_src, u32 rom_offset, u32 length)
{
#ifdef RIFT64
	// Stream-backed cartridges are read-only. Keep the original file intact.
	if (ROMCursors[0].file)
		return;
#endif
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
	u32 chunkSize = compressed ? ZIPCHUNK : (ROMUsesVM ? sizeof(input) : 32 * KB);
#ifdef RIFT64
	// Let libfat read longer runs of contiguous clusters from the SD card.
	if (!useInputBuffer && romFile_readFile == fileBrowser_libfatROM_readFile &&
	    strncmp(file->name, "sd:/", 4) == 0)
		chunkSize = 256 * KB;
#endif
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

#ifdef RIFT64
static int open_rom_stream(fileBrowser_file* file, u32 magic)
{
	if (init_byte_swap(magic) == BYTE_SWAP_BAD ||
	    (rom_byte_swap == BYTE_SWAP_BYTE && (rom_length & 1)) ||
	    (rom_byte_swap == BYTE_SWAP_HALF && (rom_length & 3)))
		return ROM_CACHE_INVALID_ROM;

	// Additional handles cost directory reads. Reserve them for ROMs whose
	// larger FAT chains benefit from keeping several seek positions.
	const u32 cursorCount = (u32)rom_length > 2 * ROMCacheSize ? ROM_CURSOR_COUNT : 1;
	for (u32 i = 0; i < cursorCount; ++i)
	{
		FILE* stream = fopen(file->name, "rb");
		if (!stream)
			break;
		// Send reads directly to aligned MEM2 pages.
		setvbuf(stream, NULL, _IONBF, 0);
		ROMCursors[i].file = stream;
		ROMCursors[i].offset = 0;
	}
	if (!ROMCursors[0].file)
		return ROM_CACHE_ERROR_READ;
	memset(ROMPages, 0, sizeof(ROMPages));
	memset(ROMPageDirectory, 0, sizeof(ROMPageDirectory));
	ROMPageClock = 0;
	ROMUnusedSlots = ROM_PAGE_COUNT;
	ROMHintStart = ROMHintCount = 0;
	ROMSweepPage = 0;
	// A Wii reads a 64 KiB page from SD in about 3 to 4 ms.
	ROMPageReadTicks = millisecs_to_ticks(4);
	ROMPrefetchFile = fopen(file->name, "rb");
	if (ROMPrefetchFile)
	{
		setvbuf(ROMPrefetchFile, NULL, _IONBF, 0);
		ROMPrefetchOffset = 0;
	}
	return rom_page(0, 1) ? 0 : ROM_CACHE_ERROR_READ;
}
#endif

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
#ifdef RIFT64
		const bool fat = strncmp(file->name, "sd:/", 4) == 0 ||
		                 strncmp(file->name, "fat:/", 5) == 0;
		if (fat && !compressed)
		{
			u32 magic;
			memcpy(&magic, &pkzip, sizeof(magic));
			return open_rom_stream(file, magic);
		}
		// Raw FAT files support random access. Large deflated ZIP entries
		// need an index or extraction before they can be streamed.
		if (romFile_readFile != fileBrowser_DVD_readFile)
			return ROM_CACHE_NEEDS_RAW_FAT;
#endif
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
#ifdef RIFT64
	// A FAT stream has its own handle. Release the browser's probe handle.
	if (romFile_deinit)
		romFile_deinit(file);
#else
	if (result != 0)
		romFile_deinit(file);
#endif
	return result;
}

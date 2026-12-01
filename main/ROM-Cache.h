/**
 * Wii64 - ROM-Cache.h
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

#ifndef ROM_CACHE_H
#define ROM_CACHE_H

#include "../fileBrowser/fileBrowser.h"
#include <gctypes.h>

/* Rom Cache stuff */
// Note: All length/size/offsets are in bytes

void ROMCache_init(fileBrowser_file*);
void ROMCache_deinit();
void ROMCache_read(u8* ram_dest, u32 rom_offset, u32 length);
void ROMCache_write(u8* ram_src, u32 rom_offset, u32 length);
int ROMCache_load(fileBrowser_file* file);
// WARNING: Not necessarily valid after another ROMCache call
void* ROMCache_pointer(u32 rom_offset);
#ifdef RIFT64
#include <stdbool.h>
void* ROMCache_code(u32 rom_offset);
bool ROMCache_take_read_error(void);
// First try a validated PI range. A cold streamed range stays pinned until
// finish copies it or cancel releases it. Only savestate creation may wait.
// For code that reads the ROM itself (rift64_hle.c): whether all of
// [offset, offset + length) is in the cache. If not, the first missing pages
// are read in the background, so a later call finds them.
bool ROMCache_range_ready(u32 offset, u32 length);
void ROMCache_yield_range(unsigned int microseconds);
// Start an upcoming range if the asynchronous reader is idle. No I/O is
// done on the caller's thread and the guest's DMA remains unchanged.
void ROMCache_prefetch_range(u32 offset, u32 length);
// Borrow up to length resident bytes. The span ends at the cache page
// boundary for streamed ROMs and is valid until the next cache operation.
// A miss returns NULL without doing I/O.
const u8* ROMCache_cached_span(u32 offset, u32 length, u32* available);
bool ROMCache_begin_dma(u32 offset, u32 length);
bool ROMCache_finish_dma(u8* destination, u32 offset, u32 length, bool wait, bool* read);
void ROMCache_yield_dma(unsigned int microseconds);
void ROMCache_cancel_dma(void);
// Reads ROM pages the game will likely want into the cache, until shortly
// before `deadline` (a gettime() tick). Called while the VI limiter waits.
void ROMCache_prefetch(u64 deadline);
#endif

/* Byteswapping stuff */
extern int rom_byte_swap;
void byte_swap(char* buffer, unsigned int length);
#define BYTE_SWAP_BAD -1
#define BYTE_SWAP_NONE 0
#define BYTE_SWAP_HALF 1
#define BYTE_SWAP_BYTE 2

#define ROM_CACHE_ERROR_READ  -1
#define ROM_CACHE_INVALID_ROM -2
#define ROM_CACHE_NEEDS_RAW_FAT -3

#endif


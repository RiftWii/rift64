/**
 * Mupen64 - savestates.c
 * Copyright (C) 2002 Hacktarux
 * Copyright (C) 2008, 2009 emu_kidid
 *
 * Mupen64 homepage: http://mupen64.emulation64.com
 * email address: hacktarux@yahoo.fr
 *                emukidid@gmail.com
 * 
 * If you want to contribute to the project please contact
 * me first (maybe someone is already making what you are
 * planning to do).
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
 * You should have received a copy of the GNU General Public
 * Licence along with this program; if not, write to the Free
 * Software Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139,
 * USA.
 *
**/ 

#include "../rift64_compat.h" /* Rift64: libogc2 */
#include <zlib.h>
#include <time.h>
#include <sys/stat.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <gccore.h>
#include "savestates.h"
#include "guifuncs.h"
#include "rom.h"
#include "../gc_memory/memory.h"
#include "../gc_memory/dma.h"
#include "../gc_memory/flashram.h"
#include "../r4300/macros.h"
#include "../r4300/r4300.h"
#include "../r4300/interupt.h"
#include "../gc_memory/TLB-Cache.h"
#include "../fileBrowser/fileBrowser-libfat.h"
#include "wii64config.h"

char* statespath = "/rift64/saves/";

extern unsigned long interp_addr;
extern int *autoinc_save_slot;
void pauseAudio(void);
void resumeAudio(void);

int savestates_job = 0;
extern BOOL hasLoadedROM;
static unsigned int savestates_slot = 0;

void savestates_select_slot(unsigned int s)
{
   if (s > 9) return;
   savestates_slot = s;
}
	
static void state_path(char* path, const char* suffix)
{
	snprintf(path, FILE_BROWSER_MAX_PATH_LEN, "%s%s%s%s.st%u%s",
	         saveStateDevice == SAVESTATEDEVICE_FAT ? "fat:" : "sd:",
	         statespath, rom_save_name(statespath), saveregionstr(), savestates_slot, suffix);
}

static int use_legacy_slot(char* path)
{
	char backup[FILE_BROWSER_MAX_PATH_LEN + 5];
	struct stat status;
	if (rom_save_name(statespath) == ROM_SETTINGS.goodname ||
	    stat(fileBrowser_libfat_saveSource(path, backup), &status) == 0 || errno != ENOENT)
		return 0;
	snprintf(path, FILE_BROWSER_MAX_PATH_LEN, "%s%s%s%s.st%u",
	         saveStateDevice == SAVESTATEDEVICE_FAT ? "fat:" : "sd:",
	         statespath, ROM_SETTINGS.goodname, saveregionstr(), savestates_slot);
	return 1;
}

// Copy only a validated state. If the card is full, use the old file in place.
static int copy_slot(const char* source, const char* target)
{
	char tmp[FILE_BROWSER_MAX_PATH_LEN + 5];
	snprintf(tmp, sizeof(tmp), "%s.tmp", target);
	FILE* in = fopen(source, "rb");
	if (!in) return 0;
	FILE* out = fopen(tmp, "wb");
	int ok = out != NULL;
	char buf[4096];
	size_t n, total = 0;
	while (ok && (n = fread(buf, 1, sizeof(buf), in))) {
		total += n;
		ok = total <= 12 * 1024 * 1024 && fwrite(buf, 1, n, out) == n;
	}
	if (ferror(in) || !total) ok = 0;
	fclose(in);
	if (out && fclose(out)) ok = 0;
	if (ok && !rename(tmp, target)) return 1;
	if (out) remove(tmp);
	return 0;
}

// The visible slot can change before the next emulated interrupt.
static char queuedPath[FILE_BROWSER_MAX_PATH_LEN];
static int writeFailed;

int savestates_failed(void)
{
	int failed = writeFailed;
	writeFailed = 0;
	return failed;
}

void savestates_description(char* text, unsigned int size)
{
	char path[FILE_BROWSER_MAX_PATH_LEN], backup[FILE_BROWSER_MAX_PATH_LEN + 5];
	struct stat status;
	state_path(path, "");
	use_legacy_slot(path);
	if (stat(fileBrowser_libfat_saveSource(path, backup), &status) != 0) {
		snprintf(text, size, "Slot %u - %s", savestates_slot, errno == ENOENT ? "Empty" : "Unavailable");
		return;
	}
	struct tm* date = localtime(&status.st_mtime);
	char stamp[32];
	if (!date || !strftime(stamp, sizeof(stamp), "%b %d, %I:%M %p", date))
		strcpy(stamp, "Saved");
	snprintf(text, size, "Slot %u - %s", savestates_slot, stamp);
}

static int read_state(gzFile f, int apply);

int savestates_exists(int mode)
{
	// Saving is queued until play resumes. Only probe the temporary file.
	char path[FILE_BROWSER_MAX_PATH_LEN];
	state_path(path, mode == SAVESTATE ? ".tmp" : "");
#ifdef RIFT64
	if (mode == LOADSTATE) {
		// Walk the same layout before touching the running game. A second
		// copy of the whole state would cost over ten MiB on Wii.
		char backup[FILE_BROWSER_MAX_PATH_LEN + 5];
		int legacy = use_legacy_slot(path);
		const char* source = fileBrowser_libfat_saveSource(path, backup);
		gzFile input = gzopen(source, "rb");
		if (!input)
			return 0;
		int valid = read_state(input, 0);
		if (gzclose(input) != Z_OK || !valid) return 0;
		state_path(queuedPath, "");
		if (legacy && !copy_slot(source, queuedPath)) strcpy(queuedPath, path);
		return 1;
	}
#endif
	FILE* f = fopen(path, mode == SAVESTATE ? "wb" : "rb");
	if (!f)
		return 0;
	int ok = fclose(f) == 0;
	if (mode == SAVESTATE)
		remove(path);
	if (ok) state_path(queuedPath, "");
	return ok;
}

void savestates_save()
{ 
#ifdef RIFT64
  writeFailed = 1;
  // Keep the queued PI event and serialize its data in RDRAM, as before.
  if (dma_pi_finish(true) == PI_DMA_FAILED) {
    remove_event(PI_INT);
    return;
  }
#endif
	char temporary[FILE_BROWSER_MAX_PATH_LEN + 5];
	char buf[1024];
	int len, i;
	snprintf(temporary, sizeof(temporary), "%s.tmp", queuedPath);
	gzFile f = gzopen(temporary, "wb");
	if (!f)
		return;
  if(stop) {
	  pauseRemovalThread();
  }
  else {
    pauseAudio();
  }  
  gzwrite(f, &rdram_register, sizeof(RDRAM_register));
	gzwrite(f, &MI_register, sizeof(mips_register));
	gzwrite(f, &pi_register, sizeof(PI_register));
	gzwrite(f, &sp_register, sizeof(SP_register));
	gzwrite(f, &rsp_register, sizeof(RSP_register));
	gzwrite(f, &si_register, sizeof(SI_register));
	gzwrite(f, &vi_register, sizeof(VI_register));
	gzwrite(f, &ri_register, sizeof(RI_register));
	gzwrite(f, &ai_register, sizeof(AI_register));
	gzwrite(f, &dpc_register, sizeof(DPC_register));
	gzwrite(f, &dps_register, sizeof(DPS_register));
#ifdef USE_EXPANSION
	gzwrite(f, rdram, 0x800000);
#else
  gzwrite(f, rdram, 0x400000);
#endif
	gzwrite(f, SP_DMEM, 0x1000);
	gzwrite(f, SP_IMEM, 0x1000);
	gzwrite(f, PIF_RAM, 0x40);
	
	save_flashram_infos(buf);
	gzwrite(f, buf, 24);
#ifdef RIFT64
	for (int side = 0; side < 2; ++side)
		for (int j = 0; j < TLB_SAVED_LEAVES; ++j)
			gzwrite(f, tlb_leaves[side][j], TLB_LEAF_WORDS * sizeof(unsigned long));
#elif !defined(USE_TLB_CACHE)
	gzwrite(f, tlb_LUT_r, 0x100000);		
	gzwrite(f, tlb_LUT_w, 0x100000);
#else
	//Traverse the TLB cache hash	and dump it
  TLBCache_dump_r(f);
	TLBCache_dump_w(f);
#endif

	gzwrite(f, &llbit, 4);
	gzwrite(f, reg, 32*8);
	for (i=0; i<32; i++) gzwrite(f, reg_cop0+i, 8); // *8 for compatibility with old versions purpose
	gzwrite(f, &lo, 8);
	gzwrite(f, &hi, 8);
	gzwrite(f, reg_cop1_fgr_64, 32*8);
	gzwrite(f, &FCR0, 4);
	gzwrite(f, &FCR31, 4);
	gzwrite(f, tlb_e, 32*sizeof(tlb));
	gzwrite(f, &interp_addr, 4);    //Dynarec should be ok with just this

	gzwrite(f, &next_interupt, 4);
	gzwrite(f, &next_vi, 4);
	gzwrite(f, &vi_field, 4);
	
	len = save_eventqueue_infos(buf, sizeof(buf));
	int written = len > 0 && gzwrite(f, buf, len) == len;
	if (gzclose(f) != Z_OK || !written || !fileBrowser_libfat_replaceSave(queuedPath, temporary))
		remove(temporary);
	else
		writeFailed = 0;
	if(stop) {
	  continueRemovalThread();
  }
  else {
    resumeAudio();
  }
}

static int read_state(gzFile f, int apply)
{
	unsigned int queue[256];
	char buf[24];
	int i;
	// Seeking forward in a gzip stream still decompresses and checks it.
#define READ_FIELD(dest, size) do { \
	if (apply ? gzread(f, dest, size) != (int)(size) : gzseek(f, size, SEEK_CUR) < 0) \
		return 0; \
} while (0)
	READ_FIELD(&rdram_register, sizeof(RDRAM_register));
	READ_FIELD(&MI_register, sizeof(mips_register));
	READ_FIELD(&pi_register, sizeof(PI_register));
	READ_FIELD(&sp_register, sizeof(SP_register));
	READ_FIELD(&rsp_register, sizeof(RSP_register));
	READ_FIELD(&si_register, sizeof(SI_register));
	READ_FIELD(&vi_register, sizeof(VI_register));
	READ_FIELD(&ri_register, sizeof(RI_register));
	READ_FIELD(&ai_register, sizeof(AI_register));
	READ_FIELD(&dpc_register, sizeof(DPC_register));
	READ_FIELD(&dps_register, sizeof(DPS_register));
#ifdef USE_EXPANSION
	READ_FIELD(rdram, 0x800000);
#else
	READ_FIELD(rdram, 0x400000);
#endif
	READ_FIELD(SP_DMEM, 0x1000);
	READ_FIELD(SP_IMEM, 0x1000);
	READ_FIELD(PIF_RAM, 0x40);
	READ_FIELD(buf, 24);
	if (apply) load_flashram_infos(buf);

#ifdef RIFT64
	if (apply) tlb_mem2_init();
	for (int side = 0; side < 2; ++side) {
		for (unsigned j = 0; j < TLB_SAVED_LEAVES; ++j) {
			unsigned long words[TLB_LEAF_WORDS];
			READ_FIELD(words, sizeof(words));
			if (apply)
				for (unsigned k = 0; k < TLB_LEAF_WORDS; ++k)
					if (words[k]) tlb_set_page(side, j * TLB_LEAF_WORDS + k, words[k]);
		}
	}
#elif !defined(USE_TLB_CACHE)
	READ_FIELD(tlb_LUT_r, 0x100000);
	READ_FIELD(tlb_LUT_w, 0x100000);
#else
	int numNodesWritten_r=0,numNodesWritten_w=0,cntr,tlbpage,tlbvalue;
	if (apply) {
		TLBCache_deinit();
		TLBCache_init();
	}
	//Load number of them..
	if (gzread(f, &numNodesWritten_r, 4) != 4 || (unsigned)numNodesWritten_r > 0x100000) return 0;
	for(cntr=0;cntr<numNodesWritten_r;cntr++)
	{
		if (gzread(f, &tlbpage, 4) != 4 || (unsigned)tlbpage >= 0x100000) return 0;
		READ_FIELD(&tlbvalue, 4);
		if (apply) TLBCache_set_r(tlbpage,tlbvalue);
	}
	if (gzread(f, &numNodesWritten_w, 4) != 4 || (unsigned)numNodesWritten_w > 0x100000) return 0;
	for(cntr=0;cntr<numNodesWritten_w;cntr++)
	{
		if (gzread(f, &tlbpage, 4) != 4 || (unsigned)tlbpage >= 0x100000) return 0;
		READ_FIELD(&tlbvalue, 4);
		if (apply) TLBCache_set_w(tlbpage,tlbvalue);
	}
#endif

	READ_FIELD(&llbit, 4);
	READ_FIELD(reg, 32*8);
	for (i=0; i<32; i++)
	{
		READ_FIELD(reg_cop0+i, 4);
		READ_FIELD(buf, 4); // for compatibility with old versions purpose
	}
	if (apply) set_fpr_pointers(Status);  // Status is reg_cop0[12]
	READ_FIELD(&lo, 8);
	READ_FIELD(&hi, 8);
	READ_FIELD(reg_cop1_fgr_64, 32*8);
	READ_FIELD(&FCR0, 4);
	READ_FIELD(&FCR31, 4);
	READ_FIELD(tlb_e, 32*sizeof(tlb));
#ifdef RIFT64
	if (apply) tlb_restore_high();
#endif
	READ_FIELD(&interp_addr, 4);       //dynarec should be ok with just this
	READ_FIELD(&next_interupt, 4);
	READ_FIELD(&next_vi, 4);
	READ_FIELD(&vi_field, 4);

#undef READ_FIELD

	// Each event has a type and count. There must be room for the end marker.
	for (unsigned int j = 0; j < sizeof(queue) / sizeof(queue[0]); j += 2) {
		if (gzread(f, &queue[j], 4) != 4)
			return 0;
		if (queue[j] == 0xFFFFFFFF) {
			int error;
			if (!j || gzread(f, buf, 1) != 0)
				return 0;
			gzerror(f, &error);
			if (error != Z_OK)
				return 0;
			if (apply) {
				for (i=0; i<0x100000; i++)
					invalid_code_set(i, 1);
				load_eventqueue_infos((char*)queue);
				last_addr = interp_addr;
			}
			return 1;
		}
		if (gzread(f, &queue[j+1], 4) != 4)
			return 0;
	}
	return 0;
}

void savestates_load()
{

	char backup[FILE_BROWSER_MAX_PATH_LEN + 5];
	gzFile f = gzopen(fileBrowser_libfat_saveSource(queuedPath, backup), "rb");
	if (!f) {
		return;
	}
	if(stop) {
	  pauseRemovalThread();
  }
  else {
    pauseAudio();
  }
#ifdef RIFT64
  dma_pi_cancel(); // The state's event queue and RDRAM replace this transfer.
#endif
	int loaded = read_state(f, 1);
	gzclose(f);
	if(stop) {
	  continueRemovalThread();
  }
  else {
    resumeAudio();
  }
	// A device error during the second pass can leave a partial restore.
	if (!loaded)
		stop = 1;
}

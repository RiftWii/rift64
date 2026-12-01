/**
 * Mupen64 - dma.c
 * Copyright (C) 2002 Hacktarux
 *
 * Mupen64 homepage: http://mupen64.emulation64.com
 * email address: hacktarux@yahoo.fr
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
#ifdef USE_GUI
#include "../gui/GUI.h"
//#define PRINT GUI_print
#else
//#define PRINT printf
#endif

#include <stdbool.h>
#include <stdio.h>
#include <malloc.h>
#include "dma.h"
#include "memory.h"
#include "../main/rom.h"
#include "../main/ROM-Cache.h"
#include "../main/rift64_profile.h"
#include "../main/guifuncs.h"
#include "../r4300/r4300.h"
#include "../r4300/interupt.h"
#include "../r4300/macros.h"
#include "../r4300/ARAM-blocks.h"
#include "../r4300/Invalid_Code.h"
#include "../r4300/ops.h"
#ifdef RIFT64
#include "../r4300/ppc/Wrappers.h"
#endif
#include "../fileBrowser/fileBrowser.h"
#include "pif.h"
#include "flashram.h"
#include "Saves.h"

#ifdef USE_EXPANSION
	#define MEMMASK 0x7FFFFF
#else
	#define MEMMASK 0x3FFFFF
#endif

#ifdef HW_RVL
#include "MEM2.h"
static unsigned char *const sram = (unsigned char*)(SRAM_LO);
#else //GC
static unsigned char sram[0x8000] __attribute__((aligned(32)));
#endif

BOOL sramWritten = FALSE;

void reset_sram(void)
{
	memset(sram, 0, 0x8000);
}

int loadSram(fileBrowser_file* savepath){
#ifdef RIFT64
	if (!rom_has_save_type(RIFT64_SAVE_SRAM))
		return 0;
#endif
	int i, result = 0;
	fileBrowser_file saveFile;
	memcpy(&saveFile, savepath, sizeof(fileBrowser_file));
	memset(&saveFile.name[0],0,FILE_BROWSER_MAX_PATH_LEN);
	sprintf((char*)saveFile.name,"%s/%s%s.sra",savepath->name,ROM_SETTINGS.goodname,saveregionstr());

	if(saveFile_readFile(&saveFile, &i, 4) == 4){ //file exists
		saveFile.offset = 0;
		if(saveFile_readFile(&saveFile, sram, 0x8000)!=0x8000) {  //error reading file
  		for (i=0; i<0x8000; i++) sram[i] = 0;
  		sramWritten = FALSE;
  		return -1;
		}
  	result = 1;
  	sramWritten = 1;
		return result;  //file read ok
	} else for (i=0; i<0x8000; i++) sram[i] = 0;  //file doesn't exist

	sramWritten = FALSE;

	return result;    //no file

}

int saveSram(fileBrowser_file* savepath){
#ifdef RIFT64
	if (!rom_has_save_type(RIFT64_SAVE_SRAM))
		return 0;
#endif
  if(!sramWritten) return 0;
	fileBrowser_file saveFile;
	memcpy(&saveFile, savepath, sizeof(fileBrowser_file));
	memset(&saveFile.name[0],0,FILE_BROWSER_MAX_PATH_LEN);
	sprintf((char*)saveFile.name,"%s/%s%s.sra",savepath->name,ROM_SETTINGS.goodname,saveregionstr());

	if(saveFile_writeFile(&saveFile, sram, 0x8000)!=0x8000)
	  return -1;

	return 1;
}

static void invalidate_pi_code(u32 start, u32 length)
{
	if (!length)
		return;

	RIFT_PROFILE_BEGIN(invalidateStart);
	const u32 end = start + length;
#ifdef RIFT64
	// Most DMA pages contain no translated code at all.
	invalidate_func_range((start & ~3u) + 0x80000000, end + 0x80000000);
	invalidate_func_range((start & ~3u) + 0xa0000000, end + 0xa0000000);
#else
	// Compiled function bounds are MIPS word-aligned. Visit each touched
	// instruction and both aliases once, including any partial endpoint.
	for (u32 address = start & ~3u; address < end; address += 4)
	{
		invalidate_func(address + 0x80000000);
		invalidate_func(address + 0xa0000000);
	}
#endif
	RIFT_PROFILE_END(RIFT_PI_INVALIDATE, invalidateStart);
}

// For code that writes RDRAM itself (rift64_hle.c): drop translations of
// what it overwrote, as a PI transfer does.
void dma_invalidate_ram_code(u32 start, u32 length)
{
	if (!interpcore)
		invalidate_pi_code(start, length);
}

#ifdef RIFT64
static struct
{
	bool pending;
	bool boot;
	u32 dram;
	u32 offset;
	u32 length;
} pendingPi;

static bool reject_pi_dma_while_busy(void)
{
	if (!pendingPi.pending)
		return false;
	// Length writes during a pending transfer signal an error. The running
	// transfer keeps the addresses and length it latched when it started.
	pi_register.read_pi_status_reg |= 4;
	return true;
}

bool dma_pi_cancel(void)
{
	if (!pendingPi.pending)
		return false;
	pendingPi.pending = false;
	ROMCache_cancel_dma();
	return true;
}
#endif

void dma_pi_read()
{
   unsigned long longueur;
   int i;

#ifdef RIFT64
   if (reject_pi_dma_while_busy())
      return;
#endif

   if (pi_register.pi_cart_addr_reg < 0x10000000)
     {
	if (pi_register.pi_cart_addr_reg >= 0x08000000 &&
	    pi_register.pi_cart_addr_reg < 0x08010000)
	  {
#ifdef RIFT64
	     if (use_flashram != 1 && rom_has_save_type(RIFT64_SAVE_SRAM))
#else
	     if (use_flashram != 1)
#endif
	       {

		  sramWritten = TRUE;

		  for (i=0; i<(pi_register.pi_rd_len_reg & 0xFFFFFE)+2; i++)
		    sram[(((pi_register.pi_cart_addr_reg-0x08000000)&0xFFFE)+i)^S8]=
		    ((unsigned char*)rdram)[(pi_register.pi_dram_addr_reg+i)^S8];

		  use_flashram = -1;
	       }
	     else
#ifdef RIFT64
	     if (rom_has_save_type(RIFT64_SAVE_FLASHRAM))
#endif
	       dma_write_flashram();
	  }
//	else
//	  printf("unknown dma read\n");

	pi_register.read_pi_status_reg |= 1;
	update_count();
	add_interupt_event(PI_INT, 0x1000/*pi_register.pi_rd_len_reg*/);

	return;
     }

   if (pi_register.pi_cart_addr_reg >= 0x1fc00000) // for paper mario
     {
	pi_register.read_pi_status_reg |= 1;
	update_count();
	add_interupt_event(PI_INT, 0x1000);
	return;
     }

   longueur = (pi_register.pi_rd_len_reg & 0xFFFFFE)+2;
   i = (pi_register.pi_cart_addr_reg-0x10000000)&0xFFFFFFE;
   longueur = (i + longueur) > rom_length ?
     (rom_length - i) : longueur;
   longueur = (pi_register.pi_dram_addr_reg + longueur) > MEMMASK ?
     (MEMMASK - pi_register.pi_dram_addr_reg) : longueur;

   if(i>rom_length || pi_register.pi_dram_addr_reg > MEMMASK)
     {
	pi_register.read_pi_status_reg |= 3;
	update_count();
	add_interupt_event(PI_INT, longueur/8);
	return;
     }

   ROMCache_write(rdramb + pi_register.pi_dram_addr_reg, i, longueur);

   if (!interpcore)
      invalidate_pi_code(pi_register.pi_cart_addr_reg, longueur);

   pi_register.read_pi_status_reg |= 3;
   update_count();
   add_interupt_event(PI_INT, longueur/8);
   return;
}

#ifdef RIFT64
static bool rom_uses_unaligned_pi_reads(void)
{
   // These releases request odd ROM offsets in their level scripts.
   // Preserve the byte address for them, like Project64's Unaligned DMA setting.
   static const struct {
      u32 crc1;
      u32 crc2;
   } compatible_roms[] = {
      {0x4a46d24b, 0x718d3def}, // Super Mario Meltdown 1.5
      {0x5950aebc, 0xc23eeed7}, // Ztar Attack Rebooted
      {0x9424e499, 0xd25adbf4}, // Mario - Escape from the Jail
      {0xaf44bc6a, 0xe22ecb38}, // SM64 - Decades Later 1.0.4
      {0xc2567895, 0xde066558}, // Star Revenge 3.5 VoCD 1.3.2
      {0xc83b1367, 0x06bf6796}, // 4th of July 64
      {0xfaade031, 0x7ba332dc}, // Super Mario Star Road 1.01
   };

   for (unsigned int index = 0; index < sizeof(compatible_roms) / sizeof(compatible_roms[0]); ++index)
     {
        if (ROM_HEADER.CRC1 == compatible_roms[index].crc1 &&
            ROM_HEADER.CRC2 == compatible_roms[index].crc2)
           return true;
     }
   return false;
}
#endif

static void complete_pi_rom_read(u32 dram, u32 length, bool boot)
{
   if (!interpcore)
      invalidate_pi_code(dram, length);

   // The IPL's DMA of the ROM entry point is when the CIC sets RDRAM size.
   if (boot)
     {
	switch(CIC_Chip)
	  {
	   case 1:
	   case 2:
	   case 3:
	   case 6:
	   case 7:
	     rdram[0x318/4] = MEMMASK + 1;
	     break;
	   case 5:
	     rdram[0x3F0/4] = MEMMASK + 1;
	     break;
	  }
     }
}

#ifdef RIFT64
bool dma_pi_transfer_pending(void)
{
	return pendingPi.pending;
}

enum PiDmaResult dma_pi_finish(bool wait)
{
   if (!pendingPi.pending)
      return PI_DMA_COMPLETE;
   bool read;
   if (!ROMCache_finish_dma(rdramb + pendingPi.dram, pendingPi.offset, pendingPi.length, wait, &read))
      return PI_DMA_PENDING;
   pendingPi.pending = false;
   if (!read)
     {
	pi_register.read_pi_status_reg = (pi_register.read_pi_status_reg & ~3) | 4;
	return PI_DMA_FAILED;
     }
   complete_pi_rom_read(pendingPi.dram, pendingPi.length, pendingPi.boot);
   return PI_DMA_COMPLETE;
}
#endif

void dma_pi_write()
{
   unsigned long longueur;
   int i;

#ifdef RIFT64
   if (reject_pi_dma_while_busy())
      return;
#endif

   if (pi_register.pi_cart_addr_reg < 0x10000000)
     {
	if (pi_register.pi_cart_addr_reg >= 0x08000000 &&
	    pi_register.pi_cart_addr_reg < 0x08010000)
	  {
#ifdef RIFT64
	     if (use_flashram != 1 && rom_has_save_type(RIFT64_SAVE_SRAM))
#else
	     if (use_flashram != 1)
#endif
	       {

		  for (i=0; i<(pi_register.pi_wr_len_reg & 0xFFFFFE)+2; i++)
		    ((unsigned char*)rdram)[(pi_register.pi_dram_addr_reg+i)^S8]=
		    sram[(((pi_register.pi_cart_addr_reg-0x08000000)&0xFFFE)+i)^S8];
		  use_flashram = -1;
	       }
	     else
#ifdef RIFT64
	     if (rom_has_save_type(RIFT64_SAVE_FLASHRAM))
#endif
	       dma_read_flashram();
	  }
	else if (pi_register.pi_cart_addr_reg >= 0x06000000 &&
		 pi_register.pi_cart_addr_reg < 0x08000000)
	  {
	  }
//	else
//	  printf("unknown dma write:%x\n", (int)pi_register.pi_cart_addr_reg);

	pi_register.read_pi_status_reg |= 1;
	update_count();
	add_interupt_event(PI_INT, /*pi_register.pi_wr_len_reg*/0x1000);

	return;
     }

   if (pi_register.pi_cart_addr_reg >= 0x1fc00000) // for paper mario
     {
	pi_register.read_pi_status_reg |= 1;
	update_count();
	add_interupt_event(PI_INT, 0x1000);
	return;
     }

   longueur = (pi_register.pi_wr_len_reg & 0xFFFFFE)+2;
   const u32 romOffset = pi_register.pi_cart_addr_reg - 0x10000000;
   i = romOffset & ~1u;
#ifdef RIFT64
   if ((romOffset & 1u) && romOffset < (u32)rom_length && rom_uses_unaligned_pi_reads())
      i = romOffset;
#endif
   longueur = (i + longueur) > rom_length ?
     (rom_length - i) : longueur;
   longueur = (pi_register.pi_dram_addr_reg + longueur) > MEMMASK ?
     (MEMMASK - pi_register.pi_dram_addr_reg) : longueur;

   if(i>rom_length || pi_register.pi_dram_addr_reg > MEMMASK)
     {
	pi_register.read_pi_status_reg |= 3;
	update_count();
	add_interupt_event(PI_INT, longueur/8);
	return;
     }

   const u32 dram = pi_register.pi_dram_addr_reg;
   const bool boot = pi_register.pi_cart_addr_reg == 0x10001000;
#ifdef RIFT64
   if (!(pi_register.read_pi_status_reg & 3) && ROMCache_begin_dma(i, longueur))
     {
	pendingPi.pending = true;
	pendingPi.dram = dram;
	pendingPi.offset = i;
	pendingPi.length = longueur;
	pendingPi.boot = boot;
     }
   else
#endif
     {
	ROMCache_read(rdramb + dram, i, longueur);
	complete_pi_rom_read(dram, longueur, boot);
     }

   pi_register.read_pi_status_reg |= 3;
   update_count();
   add_interupt_event(PI_INT, longueur/8);
   return;
}

void dma_sp_write()
{
   unsigned int i;

   unsigned int l = sp_register.sp_rd_len_reg;

   unsigned int length = ((l & 0xfff) | 7) + 1;
   unsigned int count = ((l >> 12) & 0xff) + 1;
   unsigned int skip = ((l >> 20) & 0xfff);

   unsigned char *spmem = SP_DMEMb + (sp_register.sp_mem_addr_reg & 0x1ff8);
   unsigned char *dram = rdramb + (sp_register.sp_dram_addr_reg & 0xfffff8);

   for(i=0; i<count; i++) {
     spmem = memcpy(spmem, dram, length);
     spmem += length;
     dram += length + skip;
   }
}

void dma_sp_read()
{
   unsigned int i;

   unsigned int l = sp_register.sp_wr_len_reg;

   unsigned int length = ((l & 0xfff) | 7) + 1;
   unsigned int count = ((l >> 12) & 0xff) + 1;
   unsigned int skip = ((l >> 20) & 0xfff);

   unsigned char *spmem = SP_DMEMb + (sp_register.sp_mem_addr_reg & 0x1ff8);
   unsigned char *dram = rdramb + (sp_register.sp_dram_addr_reg & 0xfffff8);

   for(i=0; i<count; i++) {
     dram = memcpy(dram, spmem, length);
     spmem += length;
     dram += length + skip;
   }
}

void dma_si_write()
{
   int i;
   if (si_register.si_pif_addr_wr64b != 0x1FC007C0)
     {
//	printf("unknown SI use\n");
	stop=1;
     }
   for (i=0; i<(64/4); i++)
     PIF_RAM[i] = sl(rdram[si_register.si_dram_addr/4+i]);
   update_pif_write();
   update_count();
   add_interupt_event(SI_INT, /*0x100*/0x900);
}

void dma_si_read()
{
   int i;
   if (si_register.si_pif_addr_rd64b != 0x1FC007C0)
     {
//	printf("unknown SI use\n");
	stop=1;
     }
   update_pif_read();
   for (i=0; i<(64/4); i++)
     rdram[si_register.si_dram_addr/4+i] = sl(PIF_RAM[i]);
   update_count();
   add_interupt_event(SI_INT, /*0x100*/0x900);
}

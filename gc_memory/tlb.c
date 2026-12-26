/**
 * Mupen64 - tlb.c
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

#include "memory.h"
#include "../r4300/r4300.h"
#include "../r4300/exception.h"
#include "../r4300/macros.h"
#include "TLB-Cache.h"
#ifdef USE_EXPANSION
	#define MEMMASK 0x7FFFFF
	#define TOPOFMEM 0x800000
#else
	#define MEMMASK 0x3FFFFF
	#define TOPOFMEM 0x400000
#endif


#ifndef USE_TLB_CACHE
#include "MEM2.h"
#ifdef RIFT64
#include <string.h>
#include "../main/rift64_profile.h"

// Even an arbitrary old snapshot can occupy only 256 leaves per table.
// Each of the 32 TLB pairs spans at most 32 MiB, or nine 4 MiB leaves
// when unaligned. Return empty leaves immediately on a remap.
typedef unsigned long TlbLeaf[TLB_LEAF_WORDS];
enum { LEAVES = TLBLUT_SIZE / sizeof(TlbLeaf) };
_Static_assert(LEAVES >= 2 * (TLB_SAVED_LEAVES + 32 * 9), "TLB pool too small");
static TlbLeaf emptyLeaf;
unsigned long* tlb_leaves[2][1024];
static unsigned short live[2][1024], available[LEAVES];
static unsigned remaining;

void tlb_mem2_init(void)
{
	for (unsigned side = 0; side < 2; ++side)
		for (unsigned i = 0; i < 1024; ++i)
			tlb_leaves[side][i] = emptyLeaf;
	memset(live, 0, sizeof(live));
	remaining = LEAVES;
	for (unsigned i = 0; i < LEAVES; ++i) available[i] = i;
}

void tlb_set_page(unsigned write, unsigned page, unsigned long value)
{
	unsigned i = page >> 10, offset = page & 1023;
	TlbLeaf* pool = (TlbLeaf*)TLBLUT_LO;
	unsigned long* leaf = tlb_leaves[write][i];
	if (leaf == emptyLeaf) {
		if (!value) return;
		if (!remaining) {
			// Defensive stop if an invalid guest mapping exceeded the hardware limit.
			stop = 1;
			return;
		}
		leaf = pool[available[--remaining]];
		memset(leaf, 0, sizeof(TlbLeaf));
		tlb_leaves[write][i] = leaf;
	}
	if (!leaf[offset] && value) ++live[write][i];
	if (leaf[offset] && !value && !--live[write][i]) {
		available[remaining++] = ((char*)leaf - TLBLUT_LO) / sizeof(TlbLeaf);
		tlb_leaves[write][i] = emptyLeaf;
		return;
	}
	leaf[offset] = value;
}

// Version 1.2 saved only the low quarter of each table. Rebuild mappings
// outside it from the saved TLB registers instead of retaining stale pages.
void tlb_restore_high(void)
{
	for (int i = 0; i < 32; ++i) {
		const tlb* e = &tlb_e[i];
		unsigned pages = (e->mask & 4095) + 1;
		for (int odd = 0; odd < 2; ++odd) {
			if (!(odd ? e->v_odd : e->v_even)) continue;
			unsigned first = ((unsigned)e->vpn2 << 1) + odd * pages;
			unsigned phys = (unsigned)(odd ? e->pfn_odd : e->pfn_even) << 12;
			if (phys >= 0x20000000 || first >= 0x100000 || pages > 0x100000 - first ||
			    (first >= 0x80000 && first + pages <= 0xc0000)) continue;
			for (unsigned j = 0; j < pages; ++j) {
				if (first + j < 0x40000) continue;
				unsigned value = 0x80000fff | (phys + (j << 12));
				tlb_set_page(0, first + j, value);
				if (odd ? e->d_odd : e->d_even) tlb_set_page(1, first + j, value);
			}
		}
	}
}
#else
unsigned long *const tlb_LUT_r = (unsigned long*)(TLBLUT_LO);
unsigned long *const tlb_LUT_w = (unsigned long*)(TLBLUT_LO+0x400000);
void tlb_mem2_init()
{
	long i;
	for(i = 0; i<(0x400000/4); i++)
	{	
		tlb_set_page(0, i, 0);
		tlb_set_page(1, i, 0);
	}
}
#endif
#endif

extern unsigned long interp_addr;
unsigned long virtual_to_physical_address(unsigned long addresse, int w)
{
#ifdef RIFT64_PROFILE
   rift64_profile_tlb();
#endif
   if (w == 1)
     {
#ifdef USE_TLB_CACHE
     	unsigned long paddr = TLBCache_get_w(addresse>>12);
     	if(paddr) return (paddr&0xFFFFF000)|(addresse&0xFFF);
#else
	if (tlb_read_page(1, addresse>>12))
	  return (tlb_read_page(1, addresse>>12)&0xFFFFF000)|(addresse&0xFFF);
#endif
     }
   else
     {
#ifdef USE_TLB_CACHE
	unsigned long paddr = TLBCache_get_r(addresse>>12);
	if(paddr) return (paddr&0xFFFFF000)|(addresse&0xFFF);
#else
	if (tlb_read_page(0, addresse>>12))
	  return (tlb_read_page(0, addresse>>12)&0xFFFFF000)|(addresse&0xFFF);
#endif
     }
   //printf("tlb exception !!! @ %x, %x, add:%x\n", addresse, w, interp_addr);
   //getchar();
   TLB_refill_exception(addresse,w);
   //return 0x80000000;
   return 0x00000000;
   /*int i;
   for (i=0; i<32; i++)
     {
	if ((tlb_e[i].vpn2 & ~(tlb_e[i].mask))
	    == ((addresse >> 13) & ~(tlb_e[i].mask)))
	  {
	     if (tlb_e[i].g || (tlb_e[i].asid == (EntryHi & 0xFF)))
	       {
		  if (addresse & tlb_e[i].check_parity_mask)
		    {
		       if (tlb_e[i].v_odd)
			 {
			    if (tlb_e[i].d_odd && w)
			      {
				 TLB_mod_exception();
				 return 0;
			      }
			    return ((addresse & ((tlb_e[i].mask << 12)|0xFFF))
				    | ((tlb_e[i].pfn_odd << 12) &
				       ~((tlb_e[i].mask << 12)|0xFFF)) 
				    | 0x80000000);
			 }
		       else
			 {
			    TLB_invalid_exception();
			    return 0;
			 }
		    }
		  else
		    {
		       if (tlb_e[i].v_even)
			 {
			    if (tlb_e[i].d_even && w)
			      {
				 TLB_mod_exception();
				 return 0;
			      }
			    return ((addresse & ((tlb_e[i].mask << 12)|0xFFF))
				    | ((tlb_e[i].pfn_even << 12) &
				       ~((tlb_e[i].mask << 12)|0xFFF))
				    | 0x80000000);
			 }
		       else
			 {
			    TLB_invalid_exception();
			    return 0;
			 }
		    }
	       }
	     else
	       {
		  printf("tlb refill inconnu\n");
		  TLB_refill_exception(addresse,w);
	       }
	  }
     }
   BadVAddr = addresse;
   TLB_refill_exception(addresse,w);
   //printf("TLB refill exception\n");
   return 0x80000000;*/
}

int probe_nop(unsigned long address)
{
   const unsigned long* instruction = fast_mem_access(address);
   return instruction && *instruction == 0;
}

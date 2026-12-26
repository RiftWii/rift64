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

#include "r4300.h"
#include "macros.h"
#include "ops.h"
#include "recomph.h"
#include "interupt.h"
#include "Invalid_Code.h"
#include "../main/md5.h"
#include "../gc_memory/memory.h"
#include "../gc_memory/TLB-Cache.h"
#include "ARAM-blocks.h"

#include <zlib.h>

uLong ZEXPORT adler32(uLong adler, const Bytef *buf, uInt len);

void TLBR()
{
   int index;
   index = Index & 0x1F;
   PageMask = tlb_e[index].mask << 13;
   EntryHi = ((tlb_e[index].vpn2 << 13) | tlb_e[index].asid);
   EntryLo0 = (tlb_e[index].pfn_even << 6) | (tlb_e[index].c_even << 3)
     | (tlb_e[index].d_even << 2) | (tlb_e[index].v_even << 1)
       | tlb_e[index].g;
   EntryLo1 = (tlb_e[index].pfn_odd << 6) | (tlb_e[index].c_odd << 3)
     | (tlb_e[index].d_odd << 2) | (tlb_e[index].v_odd << 1)
       | tlb_e[index].g;
   PC++;
}

void TLBWI()
{
   const unsigned slot = Index & 31;
   unsigned int i;
   PowerPC_block* temp_block;
   
   if (tlb_e[slot].v_even)
     {
	for (i=tlb_e[slot].start_even>>12; i<=tlb_e[slot].end_even>>12; i++)
	  {
  	  temp_block = blocks_get(i);
#ifdef USE_TLB_CACHE
		unsigned long paddr = TLBCache_get_r(i);
		if(!invalid_code_get(i) && (invalid_code_get(paddr>>12) ||
		                        invalid_code_get((paddr>>12)+0x20000)))
#else
	     if(!invalid_code_get(i) &&(invalid_code_get(tlb_read_page(0, i)>>12) ||
				    invalid_code_get((tlb_read_page(0, i)>>12)+0x20000)))
#endif
	       invalid_code_set(i, 1);
	     if (!invalid_code_get(i))
	       {
		  /*int j;
		  md5_state_t state;
		  md5_byte_t digest[16];
		  md5_init(&state);
		  md5_append(&state, 
			     (const md5_byte_t*)&rdram[(tlb_read_page(0, i)&0x7FF000)/4],
			     0x1000);
		  md5_finish(&state, digest);
		  for (j=0; j<16; j++) blocks[i]->md5[j] = digest[j];*/
#ifdef USE_TLB_CACHE
		  temp_block->adler32 = adler32(0, (const Bytef*)&rdram[(paddr&0x7FF000)/4], 0x1000);
#else
		  temp_block->adler32 = adler32(0, (const Bytef*)&rdram[(tlb_read_page(0, i)&0x7FF000)/4], 0x1000);
#endif		  
		  invalid_code_set(i, 1);
	       }
	     else if (temp_block)
	       {
		  /*int j;
		  for (j=0; j<16; j++) blocks[i]->md5[j] = 0;*/
		  temp_block->adler32 = 0;
	       }
#ifdef USE_TLB_CACHE
		TLBCache_set_r(i, 0);
#else
	     tlb_set_page(0, i, 0);
#endif
	  }
	if (tlb_e[slot].d_even)
	  for (i=tlb_e[slot].start_even>>12; i<=tlb_e[slot].end_even>>12; i++)
#ifdef USE_TLB_CACHE
		TLBCache_set_w(i, 0);
#else
	    tlb_set_page(1, i, 0);
#endif
     }
   if (tlb_e[slot].v_odd)
     {
	for (i=tlb_e[slot].start_odd>>12; i<=tlb_e[slot].end_odd>>12; i++)
	  {
  	  temp_block = blocks_get(i);
#ifdef USE_TLB_CACHE
		unsigned long paddr = TLBCache_get_r(i);
		if(!invalid_code_get(i) && (invalid_code_get(paddr>>12) ||
		                        invalid_code_get((paddr>>12)+0x20000)))
#else
	     if(!invalid_code_get(i) &&(invalid_code_get(tlb_read_page(0, i)>>12) ||
				    invalid_code_get((tlb_read_page(0, i)>>12)+0x20000)))
#endif
	       invalid_code_set(i, 1);
	     if (!invalid_code_get(i))
	       {
		  /*int j;
		  md5_state_t state;
		  md5_byte_t digest[16];
		  md5_init(&state);
		  md5_append(&state, 
			     (const md5_byte_t*)&rdram[(tlb_read_page(0, i)&0x7FF000)/4],
			     0x1000);
		  md5_finish(&state, digest);
		  for (j=0; j<16; j++) blocks[i]->md5[j] = digest[j];*/
		  
#ifdef USE_TLB_CACHE
		  temp_block->adler32 = adler32(0, (const Bytef*)&rdram[(paddr&0x7FF000)/4], 0x1000);
#else
		  temp_block->adler32 = adler32(0, (const Bytef*)&rdram[(tlb_read_page(0, i)&0x7FF000)/4], 0x1000);
#endif		  
		  invalid_code_set(i, 1);
	       }
	     else if (temp_block)
	       {
		  /*int j;
		  for (j=0; j<16; j++) blocks[i]->md5[j] = 0;*/
		  temp_block->adler32 = 0;
	       }
#ifdef USE_TLB_CACHE
		TLBCache_set_r(i, 0);
#else
	     tlb_set_page(0, i, 0);
#endif
	  }
	if (tlb_e[slot].d_odd)
	  for (i=tlb_e[slot].start_odd>>12; i<=tlb_e[slot].end_odd>>12; i++)
#ifdef USE_TLB_CACHE
		TLBCache_set_w(i, 0);
#else
	    tlb_set_page(1, i, 0);
#endif
     }
   tlb_e[slot].g = (EntryLo0 & EntryLo1 & 1);
   tlb_e[slot].pfn_even = (EntryLo0 & 0x3FFFFFC0) >> 6;
   tlb_e[slot].pfn_odd = (EntryLo1 & 0x3FFFFFC0) >> 6;
   tlb_e[slot].c_even = (EntryLo0 & 0x38) >> 3;
   tlb_e[slot].c_odd = (EntryLo1 & 0x38) >> 3;
   tlb_e[slot].d_even = (EntryLo0 & 0x4) >> 2;
   tlb_e[slot].d_odd = (EntryLo1 & 0x4) >> 2;
   tlb_e[slot].v_even = (EntryLo0 & 0x2) >> 1;
   tlb_e[slot].v_odd = (EntryLo1 & 0x2) >> 1;
   tlb_e[slot].asid = (EntryHi & 0xFF);
   tlb_e[slot].vpn2 = (EntryHi & 0xFFFFE000) >> 13;
   //tlb_e[slot].r = (EntryHi & 0xC000000000000000LL) >> 62;
   tlb_e[slot].mask = (PageMask & 0x1FFE000) >> 13;
   
   tlb_e[slot].start_even = tlb_e[slot].vpn2 << 13;
   tlb_e[slot].end_even = tlb_e[slot].start_even+
     (tlb_e[slot].mask << 12) + 0xFFF;
   tlb_e[slot].phys_even = tlb_e[slot].pfn_even << 12;
   
   if (tlb_e[slot].v_even)
     {
	if (tlb_e[slot].start_even < tlb_e[slot].end_even &&
	    !(tlb_e[slot].start_even >= 0x80000000 &&
	    tlb_e[slot].end_even < 0xC0000000) &&
	    tlb_e[slot].phys_even < 0x20000000)
	  {
	     for (i=tlb_e[slot].start_even;i<tlb_e[slot].end_even;i++){
#ifdef USE_TLB_CACHE
		TLBCache_set_r(i>>12, 0x80000000 | 
	        (tlb_e[slot].phys_even + (i - tlb_e[slot].start_even)));
#else
	       tlb_set_page(0, i>>12, 0x80000000 |
	       (tlb_e[slot].phys_even + (i - tlb_e[slot].start_even)));
#endif
	     }
	     if (tlb_e[slot].d_even)
	       for (i=tlb_e[slot].start_even;i<tlb_e[slot].end_even;i++)
#ifdef USE_TLB_CACHE
		 TLBCache_set_w(i>>12, 0x80000000 | 
	         (tlb_e[slot].phys_even + (i - tlb_e[slot].start_even)));
#else
	        tlb_set_page(1, i>>12, 0x80000000 |
	        (tlb_e[slot].phys_even + (i - tlb_e[slot].start_even)));
#endif
	  }
	
	for (i=tlb_e[slot].start_even>>12; i<=tlb_e[slot].end_even>>12; i++)
	  {
  	  temp_block = blocks_get(i);
	     /*if (blocks[i] && (blocks[i]->md5[0] || blocks[i]->md5[1] ||
			       blocks[i]->md5[2] || blocks[i]->md5[3]))
	       {
		  int j;
		  int equal = 1;
		  md5_state_t state;
		  md5_byte_t digest[16];
		  md5_init(&state);
		  md5_append(&state, 
			     (const md5_byte_t*)&rdram[(tlb_read_page(0, i)&0x7FF000)/4],
			     0x1000);
		  md5_finish(&state, digest);
		  for (j=0; j<16; j++)
		    if (digest[j] != blocks[i]->md5[j])
		      equal = 0;
		  if (equal) invalid_code_set(i, 0);
	      }*/
	     if(temp_block && temp_block->adler32)
	       {
#ifdef USE_TLB_CACHE
		  unsigned long paddr = TLBCache_get_r(i);
		  if(temp_block->adler32 == adler32(0,(const Bytef*)&rdram[(paddr&0x7FF000)/4],0x1000))
#else
		  if(temp_block->adler32 == adler32(0,(const Bytef*)&rdram[(tlb_read_page(0, i)&0x7FF000)/4],0x1000))
#endif
		    invalid_code_set(i, 0);
	       }
	  }
     }
   tlb_e[slot].start_odd = tlb_e[slot].end_even+1;
   tlb_e[slot].end_odd = tlb_e[slot].start_odd+
     (tlb_e[slot].mask << 12) + 0xFFF;
   tlb_e[slot].phys_odd = tlb_e[slot].pfn_odd << 12;
   
   if (tlb_e[slot].v_odd)
     {
	if (tlb_e[slot].start_odd < tlb_e[slot].end_odd &&
	    !(tlb_e[slot].start_odd >= 0x80000000 &&
	    tlb_e[slot].end_odd < 0xC0000000) &&
	    tlb_e[slot].phys_odd < 0x20000000)
	  {
	     for (i=tlb_e[slot].start_odd;i<tlb_e[slot].end_odd;i++)
#ifdef USE_TLB_CACHE
		TLBCache_set_r(i>>12, 0x80000000 | 
	        (tlb_e[slot].phys_odd + (i - tlb_e[slot].start_odd)));
#else
	       tlb_set_page(0, i>>12, 0x80000000 |
	       (tlb_e[slot].phys_odd + (i - tlb_e[slot].start_odd)));
#endif
	     if (tlb_e[slot].d_odd)
	       for (i=tlb_e[slot].start_odd;i<tlb_e[slot].end_odd;i++)
#ifdef USE_TLB_CACHE
		TLBCache_set_w(i>>12, 0x80000000 | 
	       (tlb_e[slot].phys_odd + (i - tlb_e[slot].start_odd)));
#else
		 tlb_set_page(1, i>>12, 0x80000000 |
	       (tlb_e[slot].phys_odd + (i - tlb_e[slot].start_odd)));
#endif
	  }
	
	for (i=tlb_e[slot].start_odd>>12; i<=tlb_e[slot].end_odd>>12; i++)
	  {
  	  temp_block = blocks_get(i);
	     /*if (blocks[i] && (blocks[i]->md5[0] || blocks[i]->md5[1] ||
			       blocks[i]->md5[2] || blocks[i]->md5[3]))
	       {
		  int j;
		  int equal = 1;
		  md5_state_t state;
		  md5_byte_t digest[16];
		  md5_init(&state);
		  md5_append(&state, 
			     (const md5_byte_t*)&rdram[(tlb_read_page(0, i)&0x7FF000)/4],
			     0x1000);
		  md5_finish(&state, digest);
		  for (j=0; j<16; j++)
		    if (digest[j] != blocks[i]->md5[j])
		      equal = 0;
		  if (equal) invalid_code_set(i, 0);
	       }*/
	     if(temp_block && temp_block->adler32)
	       {
#ifdef USE_TLB_CACHE
		  if(temp_block->adler32 == adler32(0,(const Bytef*)&rdram[(TLBCache_get_r(i)&0x7FF000)/4],0x1000))
#else
		  if(temp_block->adler32 == adler32(0,(const Bytef*)&rdram[(tlb_read_page(0, i)&0x7FF000)/4],0x1000))
#endif
		    invalid_code_set(i, 0);
	       }
	  }
     }
   PC++;
}

void TLBWR()
{
   unsigned int i;
   update_count();
   PowerPC_block* temp_block;
   Random = (Count/2 % (32 - (Wired & 31))) + (Wired & 31);

   if (tlb_e[Random].v_even)
     {
	for (i=tlb_e[Random].start_even>>12; i<=tlb_e[Random].end_even>>12; i++)
	  {
  	  temp_block = blocks_get(i);
#ifdef USE_TLB_CACHE
		unsigned long paddr = TLBCache_get_r(i);
		if(!invalid_code_get(i) && (invalid_code_get(paddr>>12) ||
		                        invalid_code_get((paddr>>12)+0x20000)))
#else
	     if(!invalid_code_get(i) &&(invalid_code_get(tlb_read_page(0, i)>>12) ||
				    invalid_code_get((tlb_read_page(0, i)>>12)+0x20000)))
#endif
	       invalid_code_set(i, 1);
	     if (!invalid_code_get(i))
	       {
		  /*int j;
		  md5_state_t state;
		  md5_byte_t digest[16];
		  md5_init(&state);
		  md5_append(&state, 
			     (const md5_byte_t*)&rdram[(tlb_read_page(0, i)&0x7FF000)/4],
			     0x1000);
		  md5_finish(&state, digest);
		  for (j=0; j<16; j++) blocks[i]->md5[j] = digest[j];*/
#ifdef USE_TLB_CACHE
		  temp_block->adler32 = adler32(0, (const Bytef*)&rdram[(paddr&0x7FF000)/4], 0x1000);
#else
		  temp_block->adler32 = adler32(0, (const Bytef*)&rdram[(tlb_read_page(0, i)&0x7FF000)/4], 0x1000);
#endif	  
		  invalid_code_set(i, 1);
	       }
	     else if (temp_block)
	       {
		  /*int j;
		  for (j=0; j<16; j++) blocks[i]->md5[j] = 0;*/
		  temp_block->adler32 = 0;
	       }
#ifdef USE_TLB_CACHE
	TLBCache_set_r(i, 0);
#else
	     tlb_set_page(0, i, 0);
#endif
	  }
	if (tlb_e[Random].d_even)
	  for (i=tlb_e[Random].start_even>>12; i<=tlb_e[Random].end_even>>12; i++)
#ifdef USE_TLB_CACHE
		TLBCache_set_w(i, 0);
#else
	    tlb_set_page(1, i, 0);
#endif
     }
   if (tlb_e[Random].v_odd)
     {
	for (i=tlb_e[Random].start_odd>>12; i<=tlb_e[Random].end_odd>>12; i++)
	  {
  	  temp_block = blocks_get(i);
#ifdef USE_TLB_CACHE
		unsigned long paddr = TLBCache_get_r(i);
		if(!invalid_code_get(i) && (invalid_code_get(paddr>>12) ||
		                        invalid_code_get((paddr>>12)+0x20000)))
#else
	     if(!invalid_code_get(i) &&(invalid_code_get(tlb_read_page(0, i)>>12) ||
				    invalid_code_get((tlb_read_page(0, i)>>12)+0x20000)))
#endif
	       invalid_code_set(i, 1);
	     if (!invalid_code_get(i))
	       {
		  /*int j;
		  md5_state_t state;
		  md5_byte_t digest[16];
		  md5_init(&state);
		  md5_append(&state, 
			     (const md5_byte_t*)&rdram[(tlb_read_page(0, i)&0x7FF000)/4],
			     0x1000);
		  md5_finish(&state, digest);
		  for (j=0; j<16; j++) blocks[i]->md5[j] = digest[j];*/
#ifdef USE_TLB_CACHE
		  temp_block->adler32 = adler32(0, (const Bytef*)&rdram[(paddr&0x7FF000)/4], 0x1000);
#else	  
		  temp_block->adler32 = adler32(0, (const Bytef*)&rdram[(tlb_read_page(0, i)&0x7FF000)/4], 0x1000);
#endif
		  
		  invalid_code_set(i, 1);
	       }
	     else if (temp_block)
	       {
		  /*int j;
		  for (j=0; j<16; j++) blocks[i]->md5[j] = 0;*/
		  temp_block->adler32 = 0;
	       }
#ifdef USE_TLB_CACHE
		TLBCache_set_r(i, 0);
#else
	     tlb_set_page(0, i, 0);
#endif
	  }
	if (tlb_e[Random].d_odd)
	  for (i=tlb_e[Random].start_odd>>12; i<=tlb_e[Random].end_odd>>12; i++)
#ifdef USE_TLB_CACHE
		TLBCache_set_w(i, 0);
#else
	    tlb_set_page(1, i, 0);
#endif
     }
   tlb_e[Random].g = (EntryLo0 & EntryLo1 & 1);
   tlb_e[Random].pfn_even = (EntryLo0 & 0x3FFFFFC0) >> 6;
   tlb_e[Random].pfn_odd = (EntryLo1 & 0x3FFFFFC0) >> 6;
   tlb_e[Random].c_even = (EntryLo0 & 0x38) >> 3;
   tlb_e[Random].c_odd = (EntryLo1 & 0x38) >> 3;
   tlb_e[Random].d_even = (EntryLo0 & 0x4) >> 2;
   tlb_e[Random].d_odd = (EntryLo1 & 0x4) >> 2;
   tlb_e[Random].v_even = (EntryLo0 & 0x2) >> 1;
   tlb_e[Random].v_odd = (EntryLo1 & 0x2) >> 1;
   tlb_e[Random].asid = (EntryHi & 0xFF);
   tlb_e[Random].vpn2 = (EntryHi & 0xFFFFE000) >> 13;
   //tlb_e[Random].r = (EntryHi & 0xC000000000000000LL) >> 62;
   tlb_e[Random].mask = (PageMask & 0x1FFE000) >> 13;
   
   tlb_e[Random].start_even = tlb_e[Random].vpn2 << 13;
   tlb_e[Random].end_even = tlb_e[Random].start_even+
     (tlb_e[Random].mask << 12) + 0xFFF;
   tlb_e[Random].phys_even = tlb_e[Random].pfn_even << 12;
   
   if (tlb_e[Random].v_even)
     {
	if (tlb_e[Random].start_even < tlb_e[Random].end_even &&
	    !(tlb_e[Random].start_even >= 0x80000000 &&
	    tlb_e[Random].end_even < 0xC0000000) &&
	    tlb_e[Random].phys_even < 0x20000000)
	  {
	     for (i=tlb_e[Random].start_even;i<tlb_e[Random].end_even;i++)
#ifdef USE_TLB_CACHE
		TLBCache_set_r(i>>12, 0x80000000 | 
	       (tlb_e[Random].phys_even + (i - tlb_e[Random].start_even)));
#else
	       tlb_set_page(0, i>>12, 0x80000000 |
	       (tlb_e[Random].phys_even + (i - tlb_e[Random].start_even)));
#endif
	     if (tlb_e[Random].d_even)
	       for (i=tlb_e[Random].start_even;i<tlb_e[Random].end_even;i++)
#ifdef USE_TLB_CACHE
		  TLBCache_set_w(i>>12, 0x80000000 | 
	          (tlb_e[Random].phys_even + (i - tlb_e[Random].start_even)));
#else
	          tlb_set_page(1, i>>12, 0x80000000 |
	          (tlb_e[Random].phys_even + (i - tlb_e[Random].start_even)));
#endif
	  }
	
	for (i=tlb_e[Random].start_even>>12; i<=tlb_e[Random].end_even>>12; i++)
	  {
  	  temp_block = blocks_get(i);
	     /*if (blocks[i] && (blocks[i]->md5[0] || blocks[i]->md5[1] ||
			       blocks[i]->md5[2] || blocks[i]->md5[3]))
	       {
		  int j;
		  int equal = 1;
		  md5_state_t state;
		  md5_byte_t digest[16];
		  md5_init(&state);
		  md5_append(&state, 
			     (const md5_byte_t*)&rdram[(tlb_read_page(0, i)&0x7FF000)/4],
			     0x1000);
		  md5_finish(&state, digest);
		  for (j=0; j<16; j++)
		    if (digest[j] != blocks[i]->md5[j])
		      equal = 0;
		  if (equal) invalid_code_set(i, 0);
	       }*/
	     if(temp_block && temp_block->adler32)
	       {
#ifdef USE_TLB_CACHE
		  if(temp_block->adler32 == adler32(0,(const Bytef*)&rdram[(TLBCache_get_r(i)&0x7FF000)/4],0x1000))
#else
		  if(temp_block->adler32 == adler32(0,(const Bytef*)&rdram[(tlb_read_page(0, i)&0x7FF000)/4],0x1000))
#endif
		     invalid_code_set(i, 0);
	       }
	  }
     }
   tlb_e[Random].start_odd = tlb_e[Random].end_even+1;
   tlb_e[Random].end_odd = tlb_e[Random].start_odd+
     (tlb_e[Random].mask << 12) + 0xFFF;
   tlb_e[Random].phys_odd = tlb_e[Random].pfn_odd << 12;
   
   if (tlb_e[Random].v_odd)
     {
	if (tlb_e[Random].start_odd < tlb_e[Random].end_odd &&
	    !(tlb_e[Random].start_odd >= 0x80000000 &&
	    tlb_e[Random].end_odd < 0xC0000000) &&
	    tlb_e[Random].phys_odd < 0x20000000)
	  {
	     for (i=tlb_e[Random].start_odd;i<tlb_e[Random].end_odd;i++)
#ifdef USE_TLB_CACHE
		TLBCache_set_r(i>>12, 0x80000000 | 
	       (tlb_e[Random].phys_odd + (i - tlb_e[Random].start_odd)));
#else
	       tlb_set_page(0, i>>12, 0x80000000 |
	       (tlb_e[Random].phys_odd + (i - tlb_e[Random].start_odd)));
#endif
	     if (tlb_e[Random].d_odd)
	       for (i=tlb_e[Random].start_odd;i<tlb_e[Random].end_odd;i++)
#ifdef USE_TLB_CACHE
		TLBCache_set_w(i>>12, 0x80000000 | 
	       (tlb_e[Random].phys_odd + (i - tlb_e[Random].start_odd)));
#else
	       tlb_set_page(1, i>>12, 0x80000000 |
	       (tlb_e[Random].phys_odd + (i - tlb_e[Random].start_odd)));
#endif
	  }
	
	for (i=tlb_e[Random].start_odd>>12; i<=tlb_e[Random].end_odd>>12; i++)
	  {
  	  temp_block = blocks_get(i);
	     /*if (blocks[i] && (blocks[i]->md5[0] || blocks[i]->md5[1] ||
	      blocks[i]->md5[2] || blocks[i]->md5[3]))
	       {
		  int j;
		  int equal = 1;
		  md5_state_t state;
		  md5_byte_t digest[16];
		  md5_init(&state);
		  md5_append(&state, 
			     (const md5_byte_t*)&rdram[(tlb_read_page(0, i)&0x7FF000)/4],
			     0x1000);
		  md5_finish(&state, digest);
		  for (j=0; j<16; j++)
		    if (digest[j] != blocks[i]->md5[j])
		      equal = 0;
		  if (equal) invalid_code_set(i, 0);
	      }*/
	     if(temp_block && temp_block->adler32)
	       {
#ifdef USE_TLB_CACHE
		  if(temp_block->adler32 == adler32(0,(const Bytef*)&rdram[(TLBCache_get_r(i)&0x7FF000)/4],0x1000))
#else
		  if(temp_block->adler32 == adler32(0,(const Bytef*)&rdram[(tlb_read_page(0, i)&0x7FF000)/4],0x1000))
#endif
		    invalid_code_set(i, 0);
	       }
	  }
     }
   PC++;
}

void TLBP()
{
   int i;
   Index |= 0x80000000;
   for (i=0; i<32; i++)
     {
	if (((tlb_e[i].vpn2 & (~tlb_e[i].mask)) ==
	     (((EntryHi & 0xFFFFE000) >> 13) & (~tlb_e[i].mask))) &&
	    ((tlb_e[i].g) ||
	     (tlb_e[i].asid == (EntryHi & 0xFF))))
	  {
	     Index = i;
	     break;
	  }
     }
   PC++;
}

int jump_marker = 0;

void ERET()
{
   update_count();
   if (Status & 0x4)
     {
	printf ("erreur dans ERET\n");
	stop=1;
     }
   else
     {
	Status &= 0xFFFFFFFD;
	jump_to(EPC);
     }
   llbit = 0;
   check_interupt();
   last_addr = PC->addr;
   if (interrupt_due(Count)) gen_interupt();
}

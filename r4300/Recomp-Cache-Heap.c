/**
 * Wii64 - Recomp-Cache-Heap.c
 * Copyright (C) 2009, 2010 Mike Slegeir
 * 
 * Cache for recompiled code using a heap to maintain LRU order
 *
 * Wii64 homepage: http://www.emulatemii.com
 * email address: tehpola@gmail.com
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


#include <ogc/lwp_heap.h>
#include <ogc/cache.h>
#include <stdlib.h>
#include <malloc.h>
#include "../gc_memory/MEM2.h"
#include "r4300.h"
#include "ppc/Recompile.h"
#include "ppc/Wrappers.h"
#include "Invalid_Code.h"
#include "Recomp-Cache.h"
#include "../main/rift64_profile.h"
#include "ARAM-blocks.h"

unsigned int nextLRU __attribute__((section(".sbss"))) = 0; /* Rift64: reached through r13 (SDAREL) */

static heap_cntrl codeHeap, metadataHeap;
static heap_cntrl* cache = NULL, * meta_cache = NULL;
static int cacheSize = 0;

#define HEAP_CHILD1(i) ((i<<1)+1)
#define HEAP_CHILD2(i) ((i<<1)+2)
#define HEAP_PARENT(i) ((i-1)>>2)

// Even if the first allocation fails, there are entries to evict.
#define INITIAL_HEAP_SIZE 256
static PowerPC_func* initialHeap[INITIAL_HEAP_SIZE];
static unsigned int heapSize = 0;
static unsigned int maxHeapSize = INITIAL_HEAP_SIZE;
static PowerPC_func** cacheHeap = initialHeap;

static void heapSwap(int i, int j){
	PowerPC_func* first = cacheHeap[i];
	PowerPC_func* second = cacheHeap[j];
	cacheHeap[i] = second;
	cacheHeap[j] = first;
	second->cache_index = i;
	first->cache_index = j;
}

static void heapUp(int i){
	// While the given element is out of order
	while(i && cacheHeap[i]->lru < cacheHeap[HEAP_PARENT(i)]->lru){
		// Swap the child with its parent
		heapSwap(i, HEAP_PARENT(i));
		// Consider its new position
		i = HEAP_PARENT(i);
	}
}

static void heapDown(int i){
	// While the given element is out of order
	while(1){
		unsigned int lru = cacheHeap[i]->lru;
		PowerPC_func* c1 = (HEAP_CHILD1(i) < heapSize) ?
		                     cacheHeap[HEAP_CHILD1(i)] : NULL;
		PowerPC_func* c2 = (HEAP_CHILD2(i) < heapSize) ?
		                     cacheHeap[HEAP_CHILD2(i)] : NULL;
		// Check against the children, swapping with the min if parent isn't
		if(c1 && lru > c1->lru && (!c2 || c1->lru < c2->lru)){
			heapSwap(i, HEAP_CHILD1(i));
			i = HEAP_CHILD1(i);
		} else if(c2 && lru > c2->lru){
			heapSwap(i, HEAP_CHILD2(i));
			i = HEAP_CHILD2(i);
		} else break;
	}
}

static void heapify(void){
	int i;
	for(i=1; i<heapSize; ++i) heapUp(i);
}

static PowerPC_func* heapPop(void);
static void free_func(PowerPC_func* func);

static void heapPush(PowerPC_func* func){
	if(heapSize == maxHeapSize){
		unsigned int capacity = 3*maxHeapSize/2 + 10;
		PowerPC_func** larger = cacheHeap == initialHeap ?
			malloc(capacity * sizeof(*larger)) :
			realloc(cacheHeap, capacity * sizeof(*larger));
		if(larger){
			if(cacheHeap == initialHeap)
				for(unsigned int i = 0; i < heapSize; ++i) larger[i] = initialHeap[i];
			cacheHeap = larger;
			maxHeapSize = capacity;
		} else {
			heapify();
			PowerPC_func* oldest = heapPop();
#ifdef RIFT64_PROFILE
			rift64_profile_evict(oldest->cache_code_size);
#endif
			cacheSize -= oldest->cache_code_size;
			free_func(oldest);
		}
	}
	// Simply add it to the end of the heap
	// No need to heapUp since its the most recently used
	func->cache_index = heapSize;
	cacheHeap[heapSize++] = func;
}

static PowerPC_func* heapPop(void){
	heapSwap(0, --heapSize);
	heapDown(0);
	return cacheHeap[heapSize];
}

static void unlink_func(PowerPC_func* func){
//	start_section(UNLINK_SECTION);
	
	// Remove any incoming links to this func
	PowerPC_func_link_node* link, * next_link;
	for(link = func->links_in; link != NULL; link = next_link){
		next_link = link->next;
		
		GEN_ORI(*(link->branch-10), 0, 0, 0);
		GEN_ORI(*(link->branch-9), 0, 0, 0);
		GEN_BLR(*link->branch, 1); // Set the linking branch to blrl
		DCStoreRange(link->branch-10, 11*sizeof(PowerPC_instr));
		ICInvalidateRange(link->branch-10, 11*sizeof(PowerPC_instr));
		
		remove_func(&link->func->links_out, func);
		MetaCache_Free(link);
	}
	func->links_in = NULL;
	
	// Remove any references to outgoing links from this func
	void remove_outgoing_links(PowerPC_func_node** node){
		if(!*node) return;
		if((*node)->left) remove_outgoing_links(&(*node)->left);
		if((*node)->right) remove_outgoing_links(&(*node)->right);

		// Remove any links this function has which point in the code
		PowerPC_func_link_node** link, ** next;
		for(link = &(*node)->function->links_in; *link != NULL; link = next){
			next = &(*link)->next;
			if((*link)->func == func){
				PowerPC_func_link_node* tmp = (*link)->next;
				MetaCache_Free(*link);
				*link = tmp;
				next = link;
			}
		}
		MetaCache_Free(*node); // Free the PowerPC_func_node*
	}
	remove_outgoing_links(&func->links_out);
	func->links_out = NULL;
	
//	end_section(UNLINK_SECTION);
}

static void free_func(PowerPC_func* func){
#ifdef DYNA_INDIRECT_CACHE_SIZE
	dyna_clear_indirect_cache();
#endif
	// Free the code associated with the func
	__lwp_heap_free(cache, func->code);
	MetaCache_Free(func->code_addr);
	// Remove any holes into this func
	PowerPC_func_hole_node* hole, * next_hole;
	for(hole = func->holes; hole != NULL; hole = next_hole){
		next_hole = hole->next;
		free(hole);
	}

	// Remove any pointers to this code
	// Remove the func from the block
	PowerPC_block* block = blocks_get(func->start_addr >> 12);
	// Invalidate the dispatch shortcut before the function can be reused.
	if (block->recent_func == func)
		block->recent_func = NULL;
	remove_func(&block->funcs, func);
	// Remove func links
	unlink_func(func);

	free(func);
}

static inline void update_lru(PowerPC_func* func){
	func->lru = nextLRU++;

	if(!nextLRU || nextLRU>0x80000000){
		// Halving preserves order apart from ties and needs no second heap.
		for(unsigned int i = 0; i < heapSize; ++i)
			cacheHeap[i]->lru >>= 1;
		nextLRU = (func->lru + 1);
	}
}

static void release(int minNeeded){
	RIFT_PROFILE_COUNT(RIFT_CACHE_EVICTION);
	// Frees alloc'ed blocks so that at least minNeeded bytes are available
	int toFree = minNeeded * 2; // Free 2x what is needed
	// Restore the heap properties to pop the LRU
	heapify();
	// Release nodes' memory until we've freed enough
	while(toFree > 0 && cacheSize){
		// Pop the LRU to be freed
		PowerPC_func* func = heapPop();
#ifdef RIFT64_PROFILE
		rift64_profile_evict(func->cache_code_size);
#endif
		toFree    -= func->cache_code_size;
		cacheSize -= func->cache_code_size;
		free_func(func);
	}
}

void RecompCache_Alloc(unsigned int size, PowerPC_func* func){
	// Allocate new memory for this code
	void* code = __lwp_heap_allocate(cache, size);
	while(!code){
		release(size);
		code = __lwp_heap_allocate(cache, size);
	}
	int num_instrs = (func->end_addr - func->start_addr) >> 2;
	void* code_addr = MetaCache_Alloc(num_instrs * sizeof(void*));

	cacheSize += size;
	func->cache_code_size = size;
	func->code = code;
	func->code_addr = code_addr;
	heapPush(func);
	// Make this function the LRU
	update_lru(func);
}

void RecompCache_Realloc(PowerPC_func* func, unsigned int new_size){
#ifdef DYNA_INDIRECT_CACHE_SIZE
	dyna_clear_indirect_cache();
#endif
	// There should be no need for the code to be preserved
	__lwp_heap_free(cache, func->code);
	func->code = __lwp_heap_allocate(cache, new_size);
	while(!func->code){
		release(new_size);
		func->code = __lwp_heap_allocate(cache, new_size);
	}
	
	// Update the size for the cache
	cacheSize += new_size - func->cache_code_size;
	func->cache_code_size = new_size;
	
	// Remove any func links since the code has changed
	unlink_func(func);
}

void RecompCache_Free(PowerPC_func* func){
	const unsigned int index = func->cache_index;
	if(index >= heapSize || cacheHeap[index] != func) return;

	// Invalidation already found the function in its page's tree.
	heapSwap(index, --heapSize);
	cacheSize -= func->cache_code_size;
	free_func(func);
}

void RecompCache_Update(PowerPC_func* func){
	update_lru(func);
}

void RecompCache_Link(PowerPC_func* src_func, PowerPC_instr* src_instr,
                      PowerPC_func* dst_func, PowerPC_instr* dst_instr){
//	start_section(LINK_SECTION);
	
	// Setup book-keeping
	// Create the incoming link info
	PowerPC_func_link_node* fln =
		MetaCache_Alloc(sizeof(PowerPC_func_link_node));
	fln->branch = src_instr;
	fln->func = src_func;
	fln->next = dst_func->links_in;
	dst_func->links_in = fln;
	// Create the outgoing link info
	insert_func(&src_func->links_out, dst_func);
	
	// Actually link the funcs
	GEN_LIS(*(src_instr-10), DYNAREG_FUNC, (unsigned int)dst_func>>16);
	GEN_ORI(*(src_instr-9), DYNAREG_FUNC,DYNAREG_FUNC, (unsigned int)dst_func);
	GEN_B(*src_instr, (PowerPC_instr*)dst_instr-src_instr, 0, 0);
	DCStoreRange(src_instr-10, 11*sizeof(PowerPC_instr));
	ICInvalidateRange(src_instr-10, 11*sizeof(PowerPC_instr));
	
//	end_section(LINK_SECTION);
}

int RecompCache_Init(void){
	if(cache) return 1;

	unsigned int capacity = RECOMP_CACHE_SIZE;
#if defined(HW_RVL) && defined(RIFT64)
	// Calls need executable MEM1. Prove that a contiguous allocation for
	// later graphics, save and menu work still fits before keeping the code.
	void* code = NULL;
	for (; capacity >= 2*MB; capacity -= 256*KB) {
		code = memalign(32, capacity);
		if (!code) continue;
		void* spare = memalign(32, 1536*KB);
		if (spare) {
			free(spare);
			break;
		}
		free(code);
		code = NULL;
	}
#else
	void* code = memalign(32, capacity);
#endif
	if(!code) return 0;

#ifdef HW_RVL
	void* metadata = RECOMPMETA_LO;
	const unsigned int metadataSize = RECOMPMETA_SIZE;
#else
	const unsigned int metadataSize = MB;
	void* metadata = memalign(32, metadataSize);
	if(!metadata){
		free(code);
		return 0;
	}
#endif
	__lwp_heap_init(&codeHeap, code, capacity, 32);
	__lwp_heap_init(&metadataHeap, metadata, metadataSize, 32);
	cache = &codeHeap;
	meta_cache = &metadataHeap;
#ifdef RIFT64_PROFILE
	rift64_profile_heaps(cache, meta_cache, capacity);
#endif
	return 1;
}

void* MetaCache_Alloc(unsigned int size){
	void* ptr = __lwp_heap_allocate(meta_cache, size);
	// While there's no room to allocate, call release
	while(!ptr){
		release(size);
		ptr = __lwp_heap_allocate(meta_cache, size);
	}
	
	return ptr;
}

void MetaCache_Free(void* ptr){
	__lwp_heap_free(meta_cache, ptr);
}

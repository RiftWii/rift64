/**
 * Wii64 - Wrappers.c
 * Copyright (C) 2008, 2009, 2010 Mike Slegeir
 * 
 * Interface between emulator code and recompiled code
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

#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "../../gui/DEBUG.h"
#include "../Invalid_Code.h"
#include "../ARAM-blocks.h"
#include "../../gc_memory/memory.h"
#include "../interupt.h"
#include "../exception.h"
#include "../r4300.h"
#include "../macros.h"
#include "../Recomp-Cache.h"
#include "Recompile.h"
#include "Wrappers.h"
#include "../../main/rift64_profile.h"
#ifdef RIFT64
#include "../../main/ROM-Cache.h"
#include "../../main/timers.h"
#endif

extern int stop;
extern unsigned long instructionCount;
inline unsigned long update_invalid_addr(unsigned long addr);
unsigned int dyna_check_cop1_unusable(unsigned int, int);
unsigned int dyna_mem(unsigned int, unsigned int, int, memType, unsigned int, int);

int noCheckInterrupt __attribute__((section(".sbss"))) = 0;

static PowerPC_instr* link_branch = NULL;
static PowerPC_func* last_func;

#ifdef DYNA_INDIRECT_CACHE_SIZE
DynaIndirectEntry dynaIndirectCache[DYNA_INDIRECT_CACHE_SIZE];

void dyna_clear_indirect_cache(void){
	memset(dynaIndirectCache, 0, sizeof(dynaIndirectCache));
}
#endif

/* Recompiled code stack frame:
 *  $sp+12  |
 *  $sp+8   | old cr
 *  $sp+4   | old lr
 *  $sp	    | old sp
 */

inline unsigned int dyna_run(PowerPC_func* func, PowerPC_instr* code){
	PowerPC_instr* return_addr;

	register void* r3  __asm__("r3");
	register void* r29 __asm__("r29") = rdram;
	register void* r30 __asm__("r30") = func;
	register void* r31 __asm__("r31") = NULL;

	end_section(TRAMP_SECTION);

	__asm__ volatile(
		"mtctr  %4        \n"
		"bl     1f        \n"
		"mflr   %3        \n"
		"lwz    %2, 12(1) \n"
		"addi   1, 1, 8   \n"
		"b      2f        \n"
		"1:               \n"
		"stwu   1, -8(1)  \n"
		"mflr   0         \n"
		"stw    0, 12(1)  \n"
		"bctr             \n"
		"2:               \n"
		: "=r" (r3), "=r" (r30), "=r" (return_addr), "=r" (link_branch)
		: "r" (code), "r" (r29), "r" (r30), "r" (r31)
		: "r0", "r2", "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r11", "r12",
		  "fr0", "fr1", "fr2", "fr3", "fr4", "fr5", "fr6", "fr7", "fr8", "fr9", "fr10", "fr11", "fr12", "fr13",
		  "lr", "ctr", "cr0", "cr1", "cr2", "cr3", "cr4", "cr5", "cr6", "cr7", "ca");

	last_func = r30;
	link_branch = link_branch == return_addr ? NULL : link_branch - 1;

	return r3;
}

void dynarec(unsigned int address){
#ifdef DYNA_INDIRECT_CACHE_SIZE
	dyna_clear_indirect_cache();
#endif
	while(!stop){
		refresh_stat();
		
		start_section(TRAMP_SECTION);
		PowerPC_block* dst_block = blocks_get(address>>12);
		unsigned long paddr = update_invalid_addr(address);
		/*
		sprintf(txtbuffer, "trampolining to 0x%08x\n", address);
		DEBUG_print(txtbuffer, DBG_USBGECKO);
		*/
		if(!paddr){
			link_branch = NULL;
			address = interp_addr;
			dst_block = blocks_get(address>>12); 
			paddr = update_invalid_addr(address);
		}
		
		if(!dst_block){
			/*sprintf(txtbuffer, "block at %08x doesn't exist\n", address&~0xFFF);
			DEBUG_print(txtbuffer, DBG_USBGECKO);*/
			dst_block = calloc(1, sizeof(PowerPC_block));
			blocks_set(address>>12, dst_block);
			dst_block->start_address = address & ~0xFFF;
			dst_block->end_address   = (address & ~0xFFF) + 0x1000;
			init_block(dst_block);
		} else if(invalid_code_get(address>>12)){
			invalidate_block(dst_block);
		}

		PowerPC_func* func = dst_block->recent_func;
		const int recent = func && address >= func->start_addr && address < func->end_addr;
		if (!recent)
			func = find_func(&dst_block->funcs, address);

		PowerPC_instr* code = func ? func->code_addr[(address - func->start_addr) >> 2] : NULL;
		if (!code) {
			/*sprintf(txtbuffer, "code at %08x is not compiled\n", address);
			DEBUG_print(txtbuffer, DBG_USBGECKO);*/
#ifdef RIFT64
			const u32 physical = paddr & 0x1ffff000;
			if (physical >= 0x10000000)
				dst_block->mips_code = ROMCache_code(physical - 0x10000000);
			else
				dst_block->mips_code = (MIPS_instr*)fast_mem_access(paddr & ~0xfff);
			if (!dst_block->mips_code)
			{
				stop = 1;
				break;
			}
#else
			dst_block->mips_code = fast_mem_access(paddr & ~0xFFF);
#endif
			RIFT_PROFILE_COUNT(RIFT_RECOMP_MISS);
			RIFT_PROFILE_BEGIN(compileStart);
			start_section(COMPILER_SECTION);
			func = recompile_block(dst_block, address);
			end_section(COMPILER_SECTION);
			RIFT_PROFILE_END(RIFT_COMPILE, compileStart);
#ifdef RIFT64_PROFILE
			rift64_profile_compile(address, compileStart);
#endif
#ifdef RIFT64
			dst_block->mips_code = NULL;
#endif
			code = func->code_addr[(address - func->start_addr) >> 2];
		} else {
			RIFT_PROFILE_COUNT(RIFT_RECOMP_HIT);
#ifdef RIFT64_PROFILE
			if (recent)
				RIFT_PROFILE_COUNT(RIFT_RECOMP_RECENT_HIT);
#endif
#ifdef USE_RECOMP_CACHE
			RecompCache_Update(func);
#endif
		}
		dst_block->recent_func = func;
		
		// Create a link if possible
		if(link_branch && !func_was_freed(last_func))
			RecompCache_Link(last_func, link_branch, func, code);
		clear_freed_funcs();

#ifdef DYNA_INDIRECT_CACHE_SIZE
		// Translated addresses must still go through the TLB on every dispatch.
		if ((address & 0xc0000000) == 0x80000000) {
			unsigned int slot = (address >> 2) & (DYNA_INDIRECT_CACHE_SIZE - 1);
			dynaIndirectCache[slot] = (DynaIndirectEntry){address, func, code, 0};
		}
#endif
		
		RIFT_PROFILE_BEGIN(runStart);
		interp_addr = address = dyna_run(func, code);
		RIFT_PROFILE_END(RIFT_RECOMPILED, runStart);

		if(!noCheckInterrupt){
			last_addr = interp_addr;
			// Check for interrupts
			if(interrupt_due(Count)){
				gen_interupt();
				address = interp_addr;
			}
		}
		noCheckInterrupt = 0;
	}
	interp_addr = address;
}

unsigned int decodeNInterpret(MIPS_instr mips, unsigned int pc,
                              int isDelaySlot){
	delay_slot = isDelaySlot; // Make sure we set delay_slot properly
	PC->addr = interp_addr = pc;
	RIFT_PROFILE_BEGIN(fallbackStart);
	start_section(INTERP_SECTION);
	prefetch_opcode(mips);
	interpret_prefetched_opcode();
	end_section(INTERP_SECTION);
	RIFT_PROFILE_END(RIFT_FALLBACK, fallbackStart);
	delay_slot = 0;

	if(interp_addr != pc + 4) noCheckInterrupt = 1;

	return interp_addr != pc + 4 ? interp_addr : 0;
}

#ifdef COMPARE_CORE
int dyna_update_count(unsigned int pc, int isDelaySlot){
#else
int dyna_update_count(unsigned int pc){
#endif
	Count += ((pc - last_addr) >> 2) * count_per_op_live;
	last_addr = pc;

#ifdef COMPARE_CORE
	if(isDelaySlot){
		interp_addr = pc;
		compare_core();
	}
#endif

	return next_interupt - Count;
}

unsigned int dyna_check_cop1_unusable(unsigned int pc, int isDelaySlot){
	// Set state so it can be recovered after exception
	delay_slot = isDelaySlot;
	PC->addr = interp_addr = pc;
	// Take a FP unavailable exception
	Cause = (11 << 2) | 0x10000000;
	exception_general();
	// Reset state
	delay_slot = 0;
	noCheckInterrupt = 1;
	// Return the address to trampoline to
	return interp_addr;
}

#ifdef RIFT64
void dyna_double_multiply(unsigned int rs, unsigned int rt, int signedMultiply){
	const uint64_t left = reg[rs];
	const uint64_t right = reg[rt];
	const int64_t leftWord = (int32_t)left;
	const int64_t rightWord = (int32_t)right;

	// Fixed-point code often uses DMULT on two sign-extended words.
	if (signedMultiply && left == (uint64_t)leftWord && right == (uint64_t)rightWord) {
		const int64_t product = leftWord * rightWord;
		lo = product;
		hi = product < 0 ? -1 : 0;
		return;
	}

	const uint64_t lowProduct = (uint64_t)(uint32_t)left * (uint32_t)right;
	const uint64_t leftCross = (left >> 32) * (uint32_t)right;
	const uint64_t rightCross = (uint32_t)left * (right >> 32);
	const uint64_t middle = (lowProduct >> 32) + (uint32_t)leftCross + (uint32_t)rightCross;
	uint64_t highProduct = (left >> 32) * (right >> 32);
	highProduct += (leftCross >> 32) + (rightCross >> 32) + (middle >> 32);

	// Each negative operand contributes a subtraction shifted by 64 bits.
	// The correction therefore affects HI alone.
	if (signedMultiply) {
		if (left >> 63)
			highProduct -= right;
		if (right >> 63)
			highProduct -= left;
	}

	lo = (middle << 32) | (uint32_t)lowProduct;
	hi = highProduct;
}

static int canSkipIdle(void){
	return !stop && !skip_jump && (Status & 7) == 1 &&
	       !(Status & Cause & 0xff00) && !interrupt_due(Count) &&
	       !((Status & 0x400) &&
	         (MI_register.mi_intr_reg & MI_register.mi_intr_mask_reg));
}

// Native code that waits for the ROM cache (rift64_hle.c) lets emulated time
// run on to the next event, as an idle loop does, so VIs and the other N64
// threads carry on meanwhile. Returns 0 when the CPU is not in a state where
// that is safe (interrupts off or one already pending), so the caller runs
// the game's own code instead.
static int canWaitForNextEvent(void){
	if (!(Status & 0x8400) || !canSkipIdle())
		return 0;
	const unsigned long ticks = next_interupt - Count;
	return ticks < 0x80000000 && ticks <= 0xffffffff - Count;
}

unsigned int dyna_next_event_budget(void){
	return canWaitForNextEvent() ? vi_idle_budget(next_interupt) : 0;
}

int dyna_wait_for_next_event(void){
	if (!canWaitForNextEvent())
		return 0;
	Count = next_interupt;
	return 1;
}

int dyna_skip_self_idle(unsigned int pc){
	// Account for the branch, its delay slot and any preceding instructions
	// since the last Count update.
	Count += ((pc + 8 - last_addr) >> 2) * count_per_op_live;
	last_addr = pc;

	if ((Status & 0x8400) && canSkipIdle()) {
		yield_idle_pi_event();
		unsigned long ticks = next_interupt - Count;
		if (ticks < 0x80000000) {
			// The ordinary interrupt check runs after each delay slot.
			// Round up to that boundary without crossing Count wrap.
			unsigned long loopTicks = 2 * count_per_op_game;
			unsigned long advance = ((ticks - 1) / loopTicks + 1) * loopTicks;
			if (advance <= 0xffffffff - Count)
				Count += advance;
		}
	}

	return stop || interrupt_due(Count);
}

static const unsigned long* schedulerThread(unsigned int address){
	unsigned int offset = address - 0x80000000;
	if ((offset & 3) || offset > sizeof(rdram) - 2 * sizeof(rdram[0]))
		return NULL;
	return &rdram[offset / sizeof(rdram[0])];
}

void dyna_skip_scheduler_idle(unsigned int queue, unsigned int tail){
	if (!canSkipIdle())
		return;

	// Libultra inserts the yielding thread ahead of lower priorities and
	// behind equal priorities. Skip only when it would run again immediately.
	unsigned int queueIndex = (queue & 0x1fffffff) >> 2;
	unsigned int ready = rdram[queueIndex];
	if (ready == tail) {
		const unsigned long* sentinel = schedulerThread(tail);
		if (!sentinel || sentinel[0] != 0 || sentinel[1] != 0xffffffff)
			return;
	} else {
		// These libultra builds place __osRunningThread two words after
		// __osRunQueue. OSThread's second word is the signed priority.
		const unsigned long* head = schedulerThread(ready);
		const unsigned long* running = schedulerThread(rdram[queueIndex + 2]);
		if (!head || !running || (long)head[1] >= (long)running[1])
			return;
	}

	// Keep Count on its original instruction phase. Resume normal
	// execution before the event so the usual check delivers it.
	unsigned long ticks = next_interupt - Count;
	if (ticks < 0x80000000) {
		--ticks;
		Count += ticks - ticks % count_per_op_game;
	}
}
#endif

void invalidate_func(unsigned int addr){
	if(!invalid_code_get(addr>>12)){
		PowerPC_block* block = blocks_get(addr>>12);
		PowerPC_func* func = find_func(&block->funcs, addr);
		if(func)
		{
			RIFT_PROFILE_COUNT(RIFT_FUNCTION_INVALIDATED);
			RecompCache_Free(func);
		}
	}
}

#ifdef RIFT64
void invalidate_func_range(unsigned int start, unsigned int end){
	while (start < end) {
		const unsigned int page = start >> 12;
		const unsigned int nextPage = (page + 1) << 12;
		const unsigned int pageEnd = nextPage < end ? nextPage : end;
		if (!invalid_code_get(page)) {
			PowerPC_block* block = blocks_get(page);
			const PowerPC_func* lastFreed = NULL;
			for (;;) {
				// The tree holds non-overlapping functions. Search by range,
				// then restart at its root since freeing can change it.
				PowerPC_func_node* node = block->funcs;
				while (node && (node->function->end_addr <= start ||
				                node->function->start_addr >= pageEnd)) {
					if (node->function->end_addr <= start)
						node = node->right;
					else
						node = node->left;
				}
				if (!node || node->function == lastFreed)
					break;  // a function the cache could not free stays
				RIFT_PROFILE_COUNT(RIFT_FUNCTION_INVALIDATED);
				lastFreed = node->function;
				RecompCache_Free(node->function);
			}
		}
		start = pageEnd;
	}
}
#endif

unsigned int dyna_mem(unsigned int addr, unsigned int value, int count,
                      memType type, unsigned int pc, int isDelaySlot){
	int i;

	PC->addr = interp_addr = pc;
	delay_slot = isDelaySlot;

	if(count < 1 || value + count > 32) abort();

	switch(type){
		case MEM_LW:
			addr &= ~3;
		case MEM_ULW:
			for(i = 0; i < count; i++){
				address = addr + i*4;
				read_word_in_memory();
				if(!address) break;
				reg[value + i] = (signed long)word;
			}
			break;
		case MEM_LWU:
			addr &= ~3;
			for(i = 0; i < count; i++){
				address = addr + i*4;
				read_word_in_memory();
				if(!address) break;
				reg[value + i] = word;
			}
			break;
		case MEM_LH:
			addr &= ~1;
			for(i = 0; i < count; i++){
				address = addr + i*2;
				read_hword_in_memory();
				if(!address) break;
				reg[value + i] = (signed short)hword;
			}
			break;
		case MEM_LHU:
			addr &= ~1;
			for(i = 0; i < count; i++){
				address = addr + i*2;
				read_hword_in_memory();
				if(!address) break;
				reg[value + i] = hword;
			}
			break;
		case MEM_LB:
			for(i = 0; i < count; i++){
				address = addr + i;
				read_byte_in_memory();
				if(!address) break;
				reg[value + i] = (signed char)byte;
			}
			break;
		case MEM_LBU:
			for(i = 0; i < count; i++){
				address = addr + i;
				read_byte_in_memory();
				if(!address) break;
				reg[value + i] = byte;
			}
			break;
		case MEM_LD:
			addr &= ~7;
		case MEM_ULD:
			for(i = 0; i < count; i++){
				address = addr + i*8;
				read_dword_in_memory();
				if(!address) break;
				reg[value + i] = dword;
			}
			break;
		case MEM_LWC1:
			addr &= ~3;
			for(i = 0; i < count; i++){
				address = addr + i*4;
				read_word_in_memory();
				if(!address) break;
				*((long*)reg_cop1_simple[value + i*2]) = word;
			}
			break;
		case MEM_LDC1:
			addr &= ~7;
			for(i = 0; i < count; i++){
				address = addr + i*8;
				read_dword_in_memory();
				if(!address) break;
				*((long long*)reg_cop1_double[value + i*2]) = dword;
			}
			break;
		case MEM_LL:
			address = addr &= ~3;
			read_word_in_memory();
			if(!address) break;
			reg[value] = (signed long)word;
			llbit = 1;
			break;
		case MEM_LLD:
			address = addr &= ~7;
			read_dword_in_memory();
			if(!address) break;
			reg[value] = dword;
			llbit = 1;
			break;
		case MEM_LWL:
			address = addr & ~3;
			read_word_in_memory();
			if(!address) break;
			if((addr & 3) == 0){
				reg[value] = (signed long)word;
			} else {
				u32 shift = (addr & 3) * 8;
				u32 mask = 0xFFFFFFFF << shift;
				reg[value] = (signed long)((reg[value] & ~mask) | ((word << shift) & mask));
			}
			break;
		case MEM_LWR:
			address = (addr + 3) & ~3;
			read_word_in_memory();
			if(!address) break;
			if((-addr & 3) == 0){
				reg[value] = (signed long)word;
			} else {
				u32 shift = (-addr & 3) * 8;
				u32 mask = 0xFFFFFFFF >> shift;
				reg[value] = (signed long)((reg[value] & ~mask) | ((word >> shift) & mask));
			}
			break;
		case MEM_LDL:
			address = addr & ~7;
			read_dword_in_memory();
			if(!address) break;
			if((addr & 7) == 0){
				reg[value] = dword;
			} else {
				u32 shift = (addr & 7) * 8;
				u64 mask = 0xFFFFFFFFFFFFFFFFLL << shift;
				reg[value] = (reg[value] & ~mask) | ((dword << shift) & mask);
			}
			break;
		case MEM_LDR:
			address = (addr + 7) & ~7;
			read_dword_in_memory();
			if(!address) break;
			if((-addr & 7) == 0){
				reg[value] = dword;
			} else {
				u32 shift = (-addr & 7) * 8;
				u64 mask = 0xFFFFFFFFFFFFFFFFLL >> shift;
				reg[value] = (reg[value] & ~mask) | ((dword >> shift) & mask);
			}
			break;
		case MEM_SW:
			addr &= ~3;
		case MEM_USW:
			for(i = 0; i < count; i++){
				address = addr + i*4;
				word = reg[value + i];
				write_word_in_memory();
			}
			invalidate_func(addr);
			break;
		case MEM_SH:
			addr &= ~1;
			for(i = 0; i < count; i++){
				address = addr + i*2;
				hword = reg[value + i];
				write_hword_in_memory();
			}
			invalidate_func(addr);
			break;
		case MEM_SB:
			for(i = 0; i < count; i++){
				address = addr + i;
				byte = reg[value + i];
				write_byte_in_memory();
			}
			invalidate_func(addr);
			break;
		case MEM_SD:
			addr &= ~7;
		case MEM_USD:
			for(i = 0; i < count; i++){
				address = addr + i*8;
				dword = reg[value + i];
				write_dword_in_memory();
			}
			invalidate_func(addr);
			break;
		case MEM_SWC1:
			addr &= ~3;
			for(i = 0; i < count; i++){
				address = addr + i*4;
				word = *((long*)reg_cop1_simple[value + i*2]);
				write_word_in_memory();
			}
			invalidate_func(addr);
			break;
		case MEM_SDC1:
			addr &= ~7;
			for(i = 0; i < count; i++){
				address = addr + i*8;
				dword = *((long long*)reg_cop1_double[value + i*2]);
				write_dword_in_memory();
			}
			invalidate_func(addr);
			break;
		case MEM_SC:
			if(llbit){
				address = addr &= ~3;
				word = reg[value];
				write_word_in_memory();
				invalidate_func(addr);
			}
			reg[value] = !!llbit;
			llbit = 0;
			break;
		case MEM_SCD:
			if(llbit){
				address = addr &= ~7;
				dword = reg[value];
				write_dword_in_memory();
				invalidate_func(addr);
			}
			reg[value] = !!llbit;
			llbit = 0;
			break;
		case MEM_SWL:
			address = addr & ~3;
			read_word_in_memory();
			if((addr & 3) == 0){
				word = reg[value];
			} else {
				u32 shift = (addr & 3) * 8;
				u32 mask = 0xFFFFFFFF >> shift;
				word = (word & ~mask) | ((reg[value] >> shift) & mask);
			}
			write_word_in_memory();
			invalidate_func(addr);
			break;
		case MEM_SWR:
			address = (addr + 3) & ~3;
			read_word_in_memory();
			if((-addr & 3) == 0){
				word = reg[value];
			} else {
				u32 shift = (-addr & 3) * 8;
				u32 mask = 0xFFFFFFFF << shift;
				word = (word & ~mask) | ((reg[value] << shift) & mask);
			}
			write_word_in_memory();
			invalidate_func(addr);
			break;
		case MEM_SDL:
			address = addr & ~7;
			read_dword_in_memory();
			if((addr & 7) == 0){
				dword = reg[value];
			} else {
				u32 shift = (addr & 7) * 8;
				u64 mask = 0xFFFFFFFFFFFFFFFFLL >> shift;
				dword = (dword & ~mask) | ((reg[value] >> shift) & mask);
			}
			write_dword_in_memory();
			invalidate_func(addr);
			break;
		case MEM_SDR:
			address = (addr + 7) & ~7;
			read_dword_in_memory();
			if((-addr & 7) == 0){
				dword = reg[value];
			} else {
				u32 shift = (-addr & 7) * 8;
				u64 mask = 0xFFFFFFFFFFFFFFFFLL << shift;
				dword = (dword & ~mask) | ((reg[value] << shift) & mask);
			}
			write_dword_in_memory();
			invalidate_func(addr);
			break;
		default:
			abort();
			break;
	}
	delay_slot = 0;

	if(interp_addr != pc) noCheckInterrupt = 1;

	return interp_addr != pc ? interp_addr : 0;
}


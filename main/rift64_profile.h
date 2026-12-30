// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef RIFT64_PROFILE_H
#define RIFT64_PROFILE_H

#ifdef RIFT64_PROFILE
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

enum Rift64ProfileSection {
	RIFT_COMPILE,
	RIFT_RECOMPILED,
	RIFT_FALLBACK,
	RIFT_RSP_GRAPHICS,
	RIFT_RSP_AUDIO,
	RIFT_GX,
	RIFT_VI_WAIT,
	RIFT_GX_WAIT,
	RIFT_ROM_MISS,
	RIFT_PI_INVALIDATE,
	RIFT_SECTION_COUNT
};

enum Rift64ProfileCounter {
	RIFT_RECOMP_HIT,
	RIFT_RECOMP_MISS,
	RIFT_FUNCTION_INVALIDATED,
	RIFT_BLOCK_INVALIDATED,
	RIFT_CACHE_FLUSH,
	RIFT_CACHE_EVICTION,
	RIFT_RECOMP_RECENT_HIT,
	RIFT_ROM_PREFETCH,
	RIFT_COUNTER_COUNT
};

void rift64_profile_evict(unsigned bytes);
void rift64_profile_compile(unsigned pc, uint64_t start);
void rift64_profile_dma(uint64_t start);
void rift64_profile_rom(uint64_t ticks, unsigned pages);
void rift64_profile_page(int change);
void rift64_profile_tlb(void);
void rift64_profile_heaps(void* code, void* notes, unsigned size);
void rift64_profile_start(void);
void rift64_profile_finish(void);
void rift64_profile_print(FILE* report);
void rift64_profile_vi(void);
void rift64_stutter_vi(uint64_t ready, uint64_t deadline, uint64_t beforeSleep, uint64_t wake);
void rift64_stutter_other(unsigned int section, uint64_t start);
void rift64_stutter_frame(void);
uint64_t rift64_profile_begin(void);
void rift64_profile_end(enum Rift64ProfileSection section, uint64_t start);
void rift64_profile_count(enum Rift64ProfileCounter counter);

#ifdef __cplusplus
}
#endif

#define RIFT_PROFILE_BEGIN(name) uint64_t name = rift64_profile_begin()
#define RIFT_PROFILE_END(section, name) rift64_profile_end(section, name)
#define RIFT_PROFILE_COUNT(counter) rift64_profile_count(counter)
#else
#define RIFT_PROFILE_BEGIN(name) ((void)0)
#define RIFT_PROFILE_END(section, name) ((void)0)
#define RIFT_PROFILE_COUNT(counter) ((void)0)
#endif

#endif

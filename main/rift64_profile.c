// SPDX-License-Identifier: GPL-2.0-or-later

#include "rift64_profile.h"

#ifdef RIFT64_PROFILE
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include <ogc/timesupp.h>
#include "rom.h"
#include "wii64config.h"

// The legacy not64 profiler measures scoped timings. Use the same idea with
// counters and a timed capture that can be copied off the console.
static struct {
	uint64_t start;
	uint64_t firstSubmission;
	uint64_t ticks[RIFT_SECTION_COUNT];
	uint64_t calls[RIFT_SECTION_COUNT];
	uint64_t counters[RIFT_COUNTER_COUNT];
	unsigned long core;
	unsigned int viCount;
	int active;
} sample;

static const char* const sectionNames[] = {
	"Recompiler compile", "Recompiled code", "Interpreter fallbacks",
	"RSP HLE graphics", "RSP HLE audio", "GX submission", "VI limiter waits",
	"GX display waits", "ROM cache misses", "PI DMA code invalidation"
};

static const char* const counterNames[] = {
	"Recompile lookup hits", "Recompile lookup misses", "Functions invalidated",
	"Blocks invalidated", "Cache flushes", "Cache eviction passes",
	"Recompile hits avoiding the function tree"
};

void rift64_profile_start(void)
{
	memset(&sample, 0, sizeof(sample));
	sample.core = dynacore;
	sample.start = gettime();
	sample.active = 1;
}

uint64_t rift64_profile_begin(void)
{
	return sample.active ? gettime() : 0;
}

void rift64_profile_end(enum Rift64ProfileSection section, uint64_t start)
{
	if (start && sample.active)
	{
		const uint64_t end = gettime();
		sample.ticks[section] += end - start;
		++sample.calls[section];
		if (section == RIFT_GX && !sample.firstSubmission)
			sample.firstSubmission = end;
	}
}

void rift64_profile_count(enum Rift64ProfileCounter counter)
{
	if (sample.active)
		++sample.counters[counter];
}

static bool write_sample(uint64_t elapsed)
{
	char path[64];
	snprintf(path, sizeof(path), "%s/profile.txt", rift64_profile_root());
	FILE* report = fopen(path, "w");
	if (!report)
		return false;

	const uint64_t hits = sample.counters[RIFT_RECOMP_HIT];
	const uint64_t misses = sample.counters[RIFT_RECOMP_MISS];
	fprintf(report, "Rift64 performance sample\nROM: %08X-%08X\nCPU core: %lu\n",
	        ROM_HEADER.CRC1, ROM_HEADER.CRC2, sample.core);
	fprintf(report, "Elapsed: %" PRIu64 " us\nVideo interrupts: %u\n",
	        (uint64_t)ticks_to_microsecs(elapsed), sample.viCount);
	fputs("Times are inclusive. GX, RSP, and fallback work may overlap outer scopes.\n"
	      "Recompile hit rate counts trampoline lookups. Linked jumps bypass the lookup.\n"
	      "Dolphin timings are not representative of Wii performance.\n\n",
	      report);
	for (int i = 0; i < RIFT_SECTION_COUNT; ++i)
	{
		fprintf(report, "%s: %" PRIu64 " us (%" PRIu64 " calls)\n",
		        sectionNames[i], (uint64_t)ticks_to_microsecs(sample.ticks[i]), sample.calls[i]);
	}
	for (int i = 0; i < RIFT_COUNTER_COUNT; ++i)
		fprintf(report, "%s: %" PRIu64 "\n", counterNames[i], sample.counters[i]);
	if (hits + misses)
		fprintf(report, "Recompile lookup hit rate: %.2f%%\n", 100.0 * hits / (hits + misses));
	else
		fputs("Recompile lookup hit rate: no lookups\n", report);
	const bool written = !ferror(report);
	return fclose(report) == 0 && written;
}

void rift64_profile_finish(void)
{
	if (!sample.active)
		return;
	sample.active = 0;
	write_sample(gettime() - sample.start);
}

void rift64_profile_vi(void)
{
	if (!sample.active)
		return;
	++sample.viCount;
	if (sample.viCount & 15)
		return;

	const uint64_t now = gettime();
	const uint64_t elapsed = now - sample.start;
	// Large ROMs can spend the first five seconds in IPL and loading.
	// Include startup work and allow five seconds of rendering, with a cap
	// so games that do not submit GX primitives still produce a report.
	const bool sampledRendering = sample.firstSubmission &&
		ticks_to_microsecs(now - sample.firstSubmission) >= 5000000;
	if ((sampledRendering || ticks_to_microsecs(elapsed) >= 15000000) &&
	    write_sample(elapsed))
		sample.active = 0;
}
#endif

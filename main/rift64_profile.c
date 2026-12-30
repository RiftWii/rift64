// SPDX-License-Identifier: GPL-2.0-or-later

#include "rift64_profile.h"
#include "../gc_audio/playback_rate.h"

#ifdef RIFT64_PROFILE
#include <inttypes.h>
#include <malloc.h>
#include <ogc/lwp_heap.h>
#include <ogc/system.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <ogc/timesupp.h>
#include "rom.h"
extern float VILimit;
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
	"Recompile hits avoiding the function tree", "ROM pages read ahead"
};

// Frame pacing: the time between video interrupts. At full speed it is one
// VI period (16.7 ms NTSC, 20 ms PAL); a longer one is a visible hitch.
// Totals alone hide those, so keep a histogram and the slowest intervals
// with what the emulator spent them on.
#define RIFT_PACE_BUCKETS 6
#define RIFT_SLOWEST 10
static const unsigned int paceLimitsUs[RIFT_PACE_BUCKETS - 1] = {
	18000, 25000, 34000, 50000, 100000
};
static const char* const paceNames[RIFT_PACE_BUCKETS] = {
	"under 18 ms", "18 to 25 ms", "25 to 34 ms", "34 to 50 ms",
	"50 to 100 ms", "over 100 ms"
};
// The sections a slow interval is broken down into, with report names.
static const enum Rift64ProfileSection spikeSections[] = {
	RIFT_ROM_MISS, RIFT_COMPILE, RIFT_FALLBACK, RIFT_RSP_GRAPHICS, RIFT_RSP_AUDIO,
	RIFT_GX, RIFT_VI_WAIT
};
static const char* const spikeNames[] = {
	"ROM reads", "compiling", "interpreter", "RSP graphics", "RSP audio",
	"GX", "waiting"
};
#define RIFT_SPIKE_PARTS (sizeof(spikeSections) / sizeof(spikeSections[0]))

static struct {
	uint64_t lastVi;
	uint64_t ticksAtLastVi[RIFT_SECTION_COUNT];
	uint32_t buckets[RIFT_PACE_BUCKETS];
	struct {
		uint64_t interval;
		uint64_t at;
		uint64_t parts[RIFT_SPIKE_PARTS];
	} slowest[RIFT_SLOWEST];
	int checkpointWritten;
} pace;

// Felk trace kept separate from the stable sample and pace layouts.
#define TRACE_CAPACITY 8192
static struct {
    uint32_t vi, at, interval, ready;
    int32_t deadline;
    uint32_t prefetch, sleep, wake;
    uint32_t parts[RIFT_SECTION_COUNT];
    uint32_t counts[RIFT_COUNTER_COUNT];
    uint32_t other[5];
} stutterTrace[TRACE_CAPACITY] __attribute__((used));
static unsigned int stutterCount;
// A test can lower the threshold (Felk: set=stutterThresholdUs:1) to trace every VI.
volatile uint32_t stutterThresholdUs __attribute__((used));
static uint64_t stutterOther[5];
static uint64_t stutterOtherLast[5];
static uint64_t stutterCounterLast[RIFT_COUNTER_COUNT];

void rift64_stutter_other(unsigned int section, uint64_t start)
{
    if (start && sample.active)
        stutterOther[section] += gettime() - start;
}

void rift64_stutter_vi(uint64_t ready, uint64_t deadline, uint64_t beforeSleep, uint64_t wake)
{
    if (!sample.active)
        return;
    const uint64_t previous = pace.lastVi;
    const uint64_t interval = wake - previous;
    const uint32_t us = ticks_to_microsecs(interval);
    const uint32_t threshold = stutterThresholdUs ? stutterThresholdUs : VILimit == 50.0f ? 20000 : 18000;
    if (previous && us >= threshold && stutterCount < TRACE_CAPACITY) {
        const unsigned int i = stutterCount++;
        stutterTrace[i].vi = sample.viCount + 1;
        stutterTrace[i].at = ticks_to_microsecs(wake - sample.start);
        stutterTrace[i].interval = us;
        stutterTrace[i].ready = ticks_to_microsecs(ready - previous);
        stutterTrace[i].deadline = deadline ? (int64_t)(deadline - previous) * 1000000 / secs_to_ticks(1) : 0;
        stutterTrace[i].prefetch = ticks_to_microsecs(beforeSleep - ready);
        stutterTrace[i].sleep = ticks_to_microsecs(wake - beforeSleep);
        stutterTrace[i].wake = (uint32_t)wake;
        for (unsigned int part = 0; part < RIFT_SECTION_COUNT; ++part)
            stutterTrace[i].parts[part] = ticks_to_microsecs(sample.ticks[part] - pace.ticksAtLastVi[part]);
        for (unsigned int part = 0; part < RIFT_COUNTER_COUNT; ++part)
            stutterTrace[i].counts[part] = sample.counters[part] - stutterCounterLast[part];
        for (unsigned int part = 0; part < 5; ++part)
            stutterTrace[i].other[part] = ticks_to_microsecs(stutterOther[part] - stutterOtherLast[part]);
    }
    memcpy(stutterCounterLast, sample.counters, sizeof(stutterCounterLast));
    memcpy(stutterOtherLast, stutterOther, sizeof(stutterOtherLast));
}

// One entry per picture the game finishes: when (microseconds since the
// sample started) and at which VI, so a summary can tell a picture that
// came late from a game's normal 20 or 30 fps rhythm.
#define FRAME_TRACE_CAPACITY 32768
static struct { uint32_t at, vi; } frameTrace[FRAME_TRACE_CAPACITY] __attribute__((used));
static unsigned int frameTraceCount __attribute__((used));

void rift64_stutter_frame(void)
{
    if (!sample.active || frameTraceCount >= FRAME_TRACE_CAPACITY)
        return;
    frameTrace[frameTraceCount].at = ticks_to_microsecs(gettime() - sample.start);
    frameTrace[frameTraceCount].vi = sample.viCount;
    ++frameTraceCount;
}

extern heap_cntrl* GXtexCache;
static heap_cntrl *codeHeapProfile, *notesHeapProfile;
static unsigned codeCapacity, resident;
static uint64_t loadTicks, lastElapsed;
static unsigned lastArena;
static struct {
	unsigned peak[4], evicted, repeats, waits, tlb, history[600], entries, overflow;
	uint64_t bytes, repeatedTicks, totalWait, longestWait;
} usage;

// Keep the original virtual PC, including aliases. Count a second compilation
// even if the game changed the instructions there since the first visit.
static unsigned compiled[32768];

void rift64_profile_compile(unsigned pc, uint64_t start)
{
	if (!start) return;
	unsigned key = (pc >> 2) + 1;
	unsigned index = (key * 2654435761u) >> 17;
	for (unsigned i = 0; i < 32; ++i, index = (index + 1) & 32767) {
		if (!compiled[index]) {
			compiled[index] = key;
			return;
		}
		if (compiled[index] == key) {
			++usage.repeats;
			usage.repeatedTicks += gettime() - start;
			return;
		}
	}
	++usage.overflow;
}

void rift64_profile_heaps(void* code, void* notes, unsigned size)
{
	codeHeapProfile = code;
	notesHeapProfile = notes;
	codeCapacity = size;
}

static void sample_memory(void)
{
	heap_cntrl* heaps[] = {GXtexCache, notesHeapProfile, codeHeapProfile};
	for (int i = 0; i < 3; ++i) {
		heap_iblock info = {0};
		if (heaps[i]) __lwp_heap_getinfo(heaps[i], &info);
		if (info.used_size > usage.peak[i]) usage.peak[i] = info.used_size;
	}
	unsigned used = mallinfo().uordblks;
	if (used > usage.peak[3]) usage.peak[3] = used;
}

void rift64_profile_evict(unsigned bytes)
{
	++usage.evicted;
	usage.bytes += bytes;
}

void rift64_profile_dma(uint64_t start)
{
	if (!start || !sample.active) return;
	uint64_t wait = gettime() - start;
	++usage.waits;
	usage.totalWait += wait;
	if (wait > usage.longestWait) usage.longestWait = wait;
}

void rift64_profile_rom(uint64_t ticks, unsigned pages)
{
	lastElapsed = 0;
	loadTicks = ticks;
	resident = pages;
}

void rift64_profile_page(int change) { resident += change; }
void rift64_profile_tlb(void) { ++usage.tlb; }

void rift64_profile_start(void)
{
	memset(&usage, 0, sizeof(usage));
	memset(compiled, 0, sizeof(compiled));
	sample_memory();
	stutterCount = 0;
	frameTraceCount = 0;
	memset(stutterOther, 0, sizeof(stutterOther));
	memset(stutterOtherLast, 0, sizeof(stutterOtherLast));
	memset(stutterCounterLast, 0, sizeof(stutterCounterLast));
	memset(&sample, 0, sizeof(sample));
	memset(&pace, 0, sizeof(pace));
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

static void print_sample(FILE* report, uint64_t elapsed)
{
	rift64_audio_report(report);
	fprintf(report, "Peak bytes sampled (textures, notes, code, MEM1 heap): %u %u %u %u\n",
	        usage.peak[0], usage.peak[1], usage.peak[2], usage.peak[3]);
	fprintf(report, "Code capacity, arena remaining: %u %u\n", codeCapacity, lastArena);
	fprintf(report, "Evicted functions, bytes: %u %" PRIu64 "\n", usage.evicted, usage.bytes);
	fprintf(report, "Repeat PCs, us, untracked: %u %" PRIu64 " %u\n", usage.repeats,
	        (uint64_t)ticks_to_microsecs(usage.repeatedTicks), usage.overflow);
	fprintf(report, "Cold PI transfers, total us, longest us: %u %" PRIu64 " %" PRIu64 "\n", usage.waits,
	        (uint64_t)ticks_to_microsecs(usage.totalWait), (uint64_t)ticks_to_microsecs(usage.longestWait));
	fprintf(report, "ROM load us, first GX us, TLB lookups: %" PRIu64 " %" PRIu64 " %u\n",
	        (uint64_t)ticks_to_microsecs(loadTicks),
	        (uint64_t)ticks_to_microsecs(sample.firstSubmission ? sample.firstSubmission - sample.start : 0), usage.tlb);
	fprintf(report, "Resident 64 KiB pages each second, final %u:", resident);
	for (unsigned i = 0; i < usage.entries; ++i) fprintf(report, " %u", usage.history[i]);
	fputc('\n', report);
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

	fputs("\nTime between video interrupts (full speed is 16.7 ms, or 20 ms in PAL games):\n", report);
	for (int i = 0; i < RIFT_PACE_BUCKETS; ++i)
		fprintf(report, "  %s: %" PRIu32 "\n", paceNames[i], pace.buckets[i]);
	fputs("Slowest intervals (seconds into the sample: length, and where the time went):\n", report);
	for (int i = 0; i < RIFT_SLOWEST && pace.slowest[i].interval; ++i)
	{
		fprintf(report, "  %.1f s: %.1f ms (",
		        ticks_to_microsecs(pace.slowest[i].at) / 1000000.0,
		        ticks_to_microsecs(pace.slowest[i].interval) / 1000.0);
		for (unsigned int part = 0; part < RIFT_SPIKE_PARTS; ++part)
		{
			fprintf(report, "%s%s %.1f", part ? ", " : "", spikeNames[part],
			        ticks_to_microsecs(pace.slowest[i].parts[part]) / 1000.0);
		}
		fputs(")\n", report);
	}
}

// Reuse the completed counters, never arbitrary file contents from the card.
void rift64_profile_print(FILE* report)
{
	if (lastElapsed) print_sample(report, lastElapsed);
}

static bool write_sample(uint64_t elapsed)
{
	sample_memory();
	lastArena = SYS_GetArena1Size();
	char path[64];
	snprintf(path, sizeof(path), "%s/profile.txt", rift64_profile_root());
	FILE* report = fopen(path, "w");
	if (!report)
		return false;

	print_sample(report, elapsed);
	// libfat keeps written sectors in its own cache until a flush. Without
	// one, turning the console off (or stopping Dolphin) cut the report short.
	fflush(report);
	fsync(fileno(report));
	const bool written = !ferror(report);
	return fclose(report) == 0 && written;
}

void rift64_profile_finish(void)
{
	if (!sample.active)
		return;
	sample.active = 0;
	lastElapsed = gettime() - sample.start;
	write_sample(lastElapsed);
}

static void record_pace(uint64_t now)
{
	if (pace.lastVi)
	{
		const uint64_t interval = now - pace.lastVi;
		const uint64_t us = ticks_to_microsecs(interval);
		int bucket = 0;
		while (bucket < RIFT_PACE_BUCKETS - 1 && us >= paceLimitsUs[bucket])
			++bucket;
		++pace.buckets[bucket];

		// Keep the slowest intervals sorted, longest first.
		int slot = RIFT_SLOWEST;
		while (slot > 0 && pace.slowest[slot - 1].interval < interval)
			--slot;
		if (slot < RIFT_SLOWEST)
		{
			memmove(&pace.slowest[slot + 1], &pace.slowest[slot],
			        (RIFT_SLOWEST - slot - 1) * sizeof(pace.slowest[0]));
			pace.slowest[slot].interval = interval;
			pace.slowest[slot].at = now - sample.start;
			for (unsigned int part = 0; part < RIFT_SPIKE_PARTS; ++part)
			{
				const enum Rift64ProfileSection section = spikeSections[part];
				pace.slowest[slot].parts[part] = sample.ticks[section] - pace.ticksAtLastVi[section];
			}
		}
	}
	pace.lastVi = now;
	memcpy(pace.ticksAtLastVi, sample.ticks, sizeof(pace.ticksAtLastVi));
}

void rift64_profile_vi(void)
{
	if (!sample.active)
		return;
	++sample.viCount;
	const uint64_t now = gettime();
	record_pace(now);
	if (!(sample.viCount & 15)) sample_memory();
	if (usage.entries < 600 && now - sample.start >= secs_to_ticks((uint64_t)usage.entries))
		usage.history[usage.entries++] = resident;
	if (sample.viCount & 15)
		return;

	const uint64_t elapsed = now - sample.start;
	// Keep sampling until the player returns to the menu, where
	// rift64_profile_finish writes the full report. Write one checkpoint
	// after a minute of play in case they turn the console off instead;
	// that write itself costs one slow interval.
	const bool minuteOfPlay = sample.firstSubmission &&
		ticks_to_microsecs(now - sample.firstSubmission) >= 60000000;
	if (!pace.checkpointWritten && (minuteOfPlay || ticks_to_microsecs(elapsed) >= 90000000))
	{
		pace.checkpointWritten = 1;
		write_sample(elapsed);
		// Leave the write out of the pacing numbers.
		pace.lastVi = 0;
	}
}
#endif

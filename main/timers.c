/****************************************************************************************
* timers.c - timer functions borrowed from mupen64 and mupen64plus, modified by sepp256
****************************************************************************************/

#include <stdio.h>
#include <unistd.h>
#include "winlnxdefs.h"
#include <ogc/timesupp.h>
#include "rom.h"
#include "timers.h"
#include "rift64_profile.h"
#include "../gc_audio/playback_rate.h"
#ifdef RIFT64
#include "ROM-Cache.h"
#include "wii64config.h"
#include "../riftwii/gcadapter.h"
#include "../gc_input/controller.h"
#endif
#include "../r4300/r4300.h"
#include "../gui/DEBUG.h"
#ifdef RIFT64
#include <ogc/system.h>
#include <ogc/machine/processor.h>
#include "../r4300/macros.h"
#include "../r4300/interupt.h"
#include "../gc_memory/memory.h"
#include "../gc_memory/dma.h"
#endif

timers Timers = {0.0, 0.0, 0, 1, 0, 100};
// Settings > Audio > Real-time Clock; see real_time_check below (Rift64 only).
char realTimeClock = 1;
float VILimit = 60.0;
static u64 viPeriod;
static u64 viDeadline;
static u64 frameSampleStart, viSampleStart;
static unsigned int frameCount, viCount;
static char lastLimitMode;

float GetVILimit(void)
{
	switch (ROM_HEADER.Country_code&0xFF)
	{
		// PAL codes
		case 0x44:
		case 0x46:
		case 0x49:
		case 0x50:
		case 0x53:
		case 0x55:
		case 0x58:
		case 0x59:
			return 50.0;
			break;

		// NTSC codes
		case 0x37:
		case 0x41:
		case 0x45:
		case 0x4a:
			return 60.0;
			break;

		// Fallback for unknown codes
		default:
			return 60.0;
	}
}

void ResetTimer(void)
{
	viDeadline = frameSampleStart = viSampleStart = 0;
	frameCount = viCount = 0;
	Timers.frameDrawn = 0;
}

void InitTimer(void)
{
	const int speed = Timers.useFpsModifier && Timers.fpsModifier > 0 ? Timers.fpsModifier : 100;
	VILimit = GetVILimit();
	viPeriod = (u64)(100.0 * secs_to_ticks(1) / (VILimit * speed) + 0.5);
	Timers.fps = Timers.vis = 0;
	ResetTimer();
}

extern int stop;

#ifdef RIFT64
// Real-time clock (Settings, Audio tab; on by default).
//
// Rift64 advances the N64's Count register by a fixed amount for every
// emulated instruction, and VIs, audio and the game's timers all fire at set
// Count values. So whatever a game computes between pictures, such as an area
// load or Ocarina of Time setting up its pause menu, took as long as those
// instructions would take an N64, even where the Wii runs them faster: the
// speed limiter then slept the difference away at the next VI.
//
// With the real-time clock, Count is never allowed ahead of the TV. An alarm
// every half millisecond compares Count with the time since the last VI, and
// while Count is ahead it stops Count (each instruction adds 0) and lets the
// game's code run on; the next tick past real time starts it again. The game
// so gets the time the limiter would have slept, and its loads and menus
// finish sooner, while VIs, audio and timers keep real time. Where the Wii is
// slower than an N64 nothing changes: Count runs per instruction as before.
// Nintendo's own N64 emulator for GameCube (zeldaret/oot-gc) likewise has
// Count follow real time instead of instructions.
static syswd_t realTimeAlarm;
static char realTimeAlarmMade;
static volatile char realTimeActive;
static volatile u32 realTimeCount;		// Count at the last VI
static volatile u64 realTimeTick;		// the time at the last VI
static volatile u32 realTimeCountsPerVI;	// Count ticks in one VI

#ifdef RIFT64_PROFILE
// Profile builds: where the time goes in a game's loading pauses. While a
// test sets pcSampleOn, the real-time clock's alarm records every half
// millisecond the last translated branch (last_addr) and what the emulator
// was doing; new_vi keeps a VI's samples only inside a picture gap, 4 or more
// VIs without a finished picture (past Ocarina's 3-VI rhythm), and drops the
// rest. Each sample's info word holds:
//   bits 0-15   a VI counter (wraps), to tell the gaps apart
//   bits 16-19  rift64_sample_stage: 1 while a native function from
//               rift64_hle.c runs
//   bit 22      inside new_vi (the limiter's sleep, read-ahead, the adapter)
//   bit 23      a cartridge transfer waiting for the ROM cache
//   bits 24-31  the RSP task running (1 graphics, 2 audio, 4 JPEG), or 0
// The sampler needs the real-time clock on (its alarm takes the samples).
#define PC_SAMPLE_CAPACITY 32768
static struct { u32 pc, info; } pcSamples[PC_SAMPLE_CAPACITY] __attribute__((used));
static volatile u32 pcSampleCount __attribute__((used));
static volatile u32 pcSampleOn __attribute__((used));
static volatile u32 pcSampleInVi;
static u32 pcSampleViStart, pcSampleVi, pcSampleGapVis;
volatile unsigned int rift64_rsp_task;		// set by rsp_hle/hle.c
volatile unsigned int rift64_sample_stage;	// set by main/rift64_hle.c

static void pc_sample(void)
{
	if (!pcSampleOn || pcSampleCount >= PC_SAMPLE_CAPACITY)
		return;
	const u32 info = (pcSampleVi & 0xffff) | ((rift64_sample_stage & 15) << 16) |
	                 (pcSampleInVi ? 0x400000 : 0) |
	                 (dma_pi_transfer_pending() ? 0x800000 : 0) |
	                 (rift64_rsp_task << 24);
	pcSamples[pcSampleCount].pc = last_addr;
	pcSamples[pcSampleCount].info = info;
	++pcSampleCount;
}

// At the start of new_vi: keep the samples of the VI just ended only if it
// lies inside a picture gap.
static void pc_sample_vi(void)
{
	pcSampleGapVis = Timers.frameDrawn ? 0 : pcSampleGapVis + 1;
	u32 level;
	_CPU_ISR_Disable(level);
	if (pcSampleGapVis < 4)
		pcSampleCount = pcSampleViStart;
	pcSampleViStart = pcSampleCount;
	_CPU_ISR_Restore(level);
	++pcSampleVi;
}
#endif

// Runs from the alarm interrupt.
static void real_time_check(syswd_t alarm, void* arg)
{
	(void)alarm;
	(void)arg;
#ifdef RIFT64_PROFILE
	pc_sample();
#endif
	if (!realTimeActive || !viPeriod)
		return;
	const u64 elapsed = gettime() - realTimeTick;
	const u32 due = realTimeCount + (u32)(elapsed * realTimeCountsPerVI / viPeriod);
	const long ahead = (long)(Count - due);
	// Far ahead means the game wrote Count itself: leave it running until the
	// next VI measures from there.
	const int hold = ahead > 0 && (unsigned long)ahead < 2 * realTimeCountsPerVI;
	count_per_op_live = hold ? 0 : count_per_op_game;
}

static u32 counts_per_vi(void)
{
	const u32 vSync = vi_register.vi_v_sync & 0x3ff;
	return vSync ? (vSync + 1) * 1500 : 500000;
}

unsigned int vi_idle_budget(unsigned long eventCount)
{
	if (!viDeadline || Timers.limitVIs != LIMITVIS_WAIT_FOR_VI ||
	    lastLimitMode != LIMITVIS_WAIT_FOR_VI)
		return 0;

	// Project an event at or before the next VI onto the limiter's clock.
	// Do not borrow sleep time from the next non-PI event.
	const unsigned long beforeVi = next_vi - eventCount;
	const u32 countsPerVI = counts_per_vi();
	if (beforeVi > countsPerVI)
		return 0;
	const u64 deadline = viDeadline + viPeriod - beforeVi * viPeriod / countsPerVI;
	const u64 now = gettime();
	if (deadline <= now)
		return 0;
	const unsigned int remaining = ticks_to_microsecs(deadline - now);
	return remaining < 3000 ? remaining : 3000;
}

// At every VI, once the limiter has waited: measure from here. Only with the
// limiter on "VI"; without a limit, or limiting by display lists, games are
// meant to run ahead of the TV.
static void real_time_rebase(char mode, u64 now)
{
	u32 level;
	if (!realTimeClock || mode != LIMITVIS_WAIT_FOR_VI) {
		_CPU_ISR_Disable(level);
		realTimeActive = 0;
		count_per_op_live = count_per_op_game;
		_CPU_ISR_Restore(level);
		return;
	}
	// The VI period in Count ticks, as gen_interupt schedules it (V_SYNC is
	// a 10-bit register).
	const u32 countsPerVI = counts_per_vi();
	_CPU_ISR_Disable(level);
	realTimeCount = Count;
	realTimeTick = now;
	realTimeCountsPerVI = countsPerVI;
	realTimeActive = 1;
	count_per_op_live = count_per_op_game;
	_CPU_ISR_Restore(level);
}

void real_time_clock_start(void)
{
	realTimeActive = 0;
	count_per_op_live = count_per_op_game;
	if (!realTimeClock)
		return;
	if (!realTimeAlarmMade)
		realTimeAlarmMade = SYS_CreateAlarm(&realTimeAlarm) == 0;
	if (!realTimeAlarmMade)
		return;
	const struct timespec period = {0, 500 * 1000};
	SYS_SetPeriodicAlarm(realTimeAlarm, &period, &period, real_time_check, NULL);
}

void real_time_clock_stop(void)
{
	realTimeActive = 0;
	if (realTimeAlarmMade)
		SYS_CancelAlarm(realTimeAlarm);
	count_per_op_live = count_per_op_game;
}
#endif

static int sample_rate(u64 now, u64* start, unsigned int* count, float* rate)
{
	int sampled = 0;
	if (!*start) {
		*start = now;
	} else if (now - *start >= millisecs_to_ticks(500)) {
		sampled = 1;
		*rate = (float)*count * secs_to_ticks(1) / (now - *start);
		*start = now;
		*count = 0;
	}
	++*count;
	return sampled;
}

void new_frame(void)
{
	if (stop) {
		frameSampleStart = 0;
		frameCount = 0;
		return;
	}
	Timers.frameDrawn = 1;
#ifdef RIFT64_PROFILE
    rift64_stutter_frame();
#endif
	sample_rate(gettime(), &frameSampleStart, &frameCount, &Timers.fps);
}

void new_vi(void)
{
	if (stop) {
		ResetTimer();
		return;
	}

#ifdef RIFT64
#ifdef RIFT64_PROFILE
    const u64 attachStart = rift64_profile_begin();
	pc_sample_vi();
	pcSampleInVi = 1;
#endif
	if (gcadapter_poll() && padAutoAssign == PADAUTOASSIGN_AUTOMATIC)
		auto_assign_controllers();
#ifdef RIFT64_PROFILE
    rift64_stutter_other(0, attachStart);
#endif
#endif

	start_section(IDLE_SECTION);
	u64 now = gettime();
#ifdef RIFT64_PROFILE
    const u64 ready = now;
    u64 beforeSleep = now;
#endif
	const char mode = Timers.limitVIs;
	if (mode) {
		if (!viDeadline || mode != lastLimitMode)
			viDeadline = now;
		else
			viDeadline += viPeriod;

		// Bound catch-up after a stall and backlog when a game stops drawing.
		if ((viDeadline < now && now - viDeadline > viPeriod) ||
		    (viDeadline > now && viDeadline - now > secs_to_ticks(1)))
			viDeadline = now;

		if (viDeadline > now && (mode != 2 || Timers.frameDrawn)) {
			unsigned int wait = ticks_to_microsecs(viDeadline - now);
			if (wait) {
				RIFT_PROFILE_BEGIN(waitStart);
#ifdef RIFT64
				// Spend the wait reading ROM pages ahead, then sleep the rest.
				ROMCache_prefetch(viDeadline);
				const u64 after = gettime();
#ifdef RIFT64_PROFILE
                beforeSleep = after;
#endif
				wait = after < viDeadline ? ticks_to_microsecs(viDeadline - after) : 0;
				if (wait)
#endif
				usleep(wait);
				RIFT_PROFILE_END(RIFT_VI_WAIT, waitStart);
				now = gettime();
			}
		}
	} else {
		viDeadline = 0;
	}
#ifdef RIFT64
	real_time_rebase(mode, now);
#endif

	lastLimitMode = mode;
	Timers.frameDrawn = 0;
	if (sample_rate(now, &viSampleStart, &viCount, &Timers.vis))
		rift64_audio_speed(Timers.vis, VILimit);
	end_section(IDLE_SECTION);
#ifdef RIFT64_PROFILE
    rift64_stutter_vi(ready, viDeadline, beforeSleep, gettime());
	pcSampleInVi = 0;
	rift64_profile_vi();
#endif
}

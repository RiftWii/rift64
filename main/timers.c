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
#ifdef RIFT64
#include "ROM-Cache.h"
#include "wii64config.h"
#include "../riftwii/gcadapter.h"
#include "../gc_input/controller.h"
#endif
#include "../r4300/r4300.h"
#include "../gui/DEBUG.h"

timers Timers = {0.0, 0.0, 0, 1, 0, 100};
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

static void sample_rate(u64 now, u64* start, unsigned int* count, float* rate)
{
	if (!*start) {
		*start = now;
	} else if (now - *start >= millisecs_to_ticks(500)) {
		*rate = (float)*count * secs_to_ticks(1) / (now - *start);
		*start = now;
		*count = 0;
	}
	++*count;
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

	lastLimitMode = mode;
	Timers.frameDrawn = 0;
	sample_rate(now, &viSampleStart, &viCount, &Timers.vis);
	end_section(IDLE_SECTION);
#ifdef RIFT64_PROFILE
    rift64_stutter_vi(ready, viDeadline, beforeSleep, gettime());
	rift64_profile_vi();
#endif
}

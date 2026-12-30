/*
 * Copyright (c) 2013 Extrems <metaradil@gmail.com>
 *
 * This file is part of Not64.
 *
 * Not64 is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * Not64 is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with Not64; if not, write to the Free Software Foundation, Inc.,
 * 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
 */

#include "../main/winlnxdefs.h"
#include <gccore.h>
#include <string.h>
#include <aesndlib.h>

#include "AudioPlugin.h"
#include "playback_rate.h"
#include "Audio_#1.1.h"
#include "../main/timers.h"
#include "../main/wii64config.h"
#include "../gc_memory/memory.h"

AUDIO_INFO AudioInfo;
#define DEFAULT_FREQUENCY 33600
#define BUFFER_SIZE (DSP_STREAMBUFFER_SIZE * 64)
static char buffer[BUFFER_SIZE];
static const char silence[DSP_STREAMBUFFER_SIZE] __attribute__((aligned(32)));
static const char *end_ptr = buffer + BUFFER_SIZE;
static char *write_ptr, *read_ptr;
static volatile unsigned int buffered;
static unsigned int freq = DEFAULT_FREQUENCY;
static AESNDPB *voice;
static float appliedScale = 1.0f;
static float previousScale = 1.0f;
static float targetScale = 1.0f;
static float lowestScale, highestScale;
static unsigned int dropped, lastGaps;
static volatile unsigned int gaps;
static volatile int playing, streamStarted;
static volatile unsigned int startupWait;

char audioEnabled;
char scalePitch;

static void aesnd_callback(AESNDPB *pb, uint32_t state)
{
	if (state == VOICE_STATE_STREAM) {
		// Leave at most two extra blocks in reserve at startup (~18 ms at
		// 32 kHz). Short transfers still play even if no more data arrives.
		if (playing && !streamStarted && buffered >= DSP_STREAMBUFFER_SIZE &&
		    buffered < 3 * DSP_STREAMBUFFER_SIZE && startupWait < 2) {
			++startupWait;
			AESND_SetVoiceBuffer(pb, silence, sizeof(silence));
		} else if (buffered >= DSP_STREAMBUFFER_SIZE) {
			AESND_SetVoiceBuffer(pb, read_ptr, DSP_STREAMBUFFER_SIZE);
			read_ptr += DSP_STREAMBUFFER_SIZE;
			if (read_ptr >= end_ptr)
				read_ptr = buffer;
			buffered -= DSP_STREAMBUFFER_SIZE;
			if (playing) streamStarted = 1;
		} else {
			if (playing && streamStarted) ++gaps;
			AESND_SetVoiceBuffer(pb, silence, sizeof(silence));
		}
	}
}

static void reset_buffer(void)
{
	write_ptr = buffer;
	read_ptr = buffer;
	buffered = 0;
}

EXPORT void CALL AiDacrateChanged(int SystemType)
{
	const unsigned int divisor = (*AudioInfo.AI_DACRATE_REG & 0x3fff) + 1;
	switch (SystemType) {
		case SYSTEM_NTSC:
			freq = 48681812 / divisor;
			break;
		case SYSTEM_PAL:
			freq = 49656530 / divisor;
			break;
		case SYSTEM_MPAL:
			freq = 48628316 / divisor;
			break;
		default:
			freq = DEFAULT_FREQUENCY;
	}
	
	if (voice) {
		AESND_SetVoiceFrequency(voice, freq);
		appliedScale = 1.0f;
	}
}

void rift64_audio_speed(float measured, float target)
{
	const float current = rift64_pitch_scale(scalePitch, measured, target);
	// If the output actually ran dry, follow the slowdown now. Waiting
	// for confirmation here can turn a small dip into repeated gaps.
	const unsigned int empty = gaps;
	targetScale = rift64_pitch_target(previousScale, current, empty != lastGaps);
	lastGaps = empty;
	previousScale = current;
}

EXPORT void CALL AiLenChanged(void)
{
	if (!audioEnabled || !voice)
		return;

	const size_t offset = *AudioInfo.AI_DRAM_ADDR_REG & 0xFFFFFF;
	const size_t length = *AudioInfo.AI_LEN_REG;
	if (!length || offset >= sizeof(rdram) || length > sizeof(rdram) - offset)
		return;

	// The callback can only consume committed bytes. A single producer
	// can fill free space with interrupts on, then publish the new length.
	if (length < BUFFER_SIZE - buffered) {
		const BYTE *stream = AudioInfo.RDRAM + offset;
		const size_t first = MIN((size_t)(end_ptr - write_ptr), length);
		memcpy(write_ptr, stream, first);
		write_ptr += first;
		if (write_ptr == end_ptr)
			write_ptr = buffer;
		if (first != length) {
			memcpy(write_ptr, stream + first, length - first);
			write_ptr += length - first;
		}

		const uint32_t level = IRQ_Disable();
		buffered += length;
		IRQ_Restore(level);
	} else {
		++dropped;
	}

	// With pitch matching off, an overspeed sample used to raise the
	// frequency and leave it there even after playback returned to normal.
	const float scale = targetScale;
	if (scale != appliedScale) {
		AESND_SetVoiceFrequencyRatio(voice, (scale * freq) / DSP_DEFAULT_FREQ);
		appliedScale = scale;
		if (scale < lowestScale) lowestScale = scale;
		if (scale > highestScale) highestScale = scale;
	}
}

EXPORT void CALL CloseDLL(void)
{
	if (voice)
		AESND_FreeVoice(voice);
	voice = NULL;
}

EXPORT BOOL CALL InitiateAudio(AUDIO_INFO Audio_Info)
{
	AudioInfo = Audio_Info;
	AESND_Init();
	
	voice = AESND_AllocateVoice(aesnd_callback);
	if (voice == NULL) return FALSE;
	
	AESND_SetVoiceFormat(voice, VOICE_STEREO16);
	AESND_SetVoiceStream(voice, true);
	
	return TRUE;
}

EXPORT void CALL RomOpen(void)
{
	if (!voice)
		return;
	const uint32_t level = IRQ_Disable();
	reset_buffer();
	lowestScale = highestScale = 1.0f;
	dropped = 0;
	gaps = 0;
	lastGaps = 0;
	playing = 0;
	streamStarted = 0;
	AESND_SetVoiceStop(voice, false);
	IRQ_Restore(level);
}

EXPORT void CALL RomClosed(void)
{
	if (voice)
		AESND_SetVoiceStop(voice, true);
}

EXPORT void CALL ProcessAlist(void)
{
}

void pauseAudio(void)
{
	playing = 0;
	if (!voice)
		return;
	AESND_SetVoiceLoop(voice, false);
	AESND_SetVoiceMute(voice, true);
}

void resumeAudio(void)
{
	if (!voice)
		return;
	previousScale = targetScale = 1.0f;
	appliedScale = lowestScale = highestScale = 1.0f;
	dropped = 0;
	gaps = 0;
	lastGaps = 0;
	streamStarted = 0;
	startupWait = 0;
	playing = audioEnabled;
	AESND_SetVoiceFrequency(voice, freq);
	AESND_SetVoiceLoop(voice, !scalePitch);
	AESND_SetVoiceMute(voice, !audioEnabled);
}

void rift64_audio_report(FILE* output)
{
	if (!voice || !streamStarted) {
		if (dropped) fprintf(output, "No audio output yet, %u dropped transfers.\n", dropped);
		return;
	}
	fprintf(output, "Audio in last run: silent buffers %u, dropped transfers %u, pitch %.2f%% to %.2f%%\n",
	        gaps, dropped, lowestScale * 100.0f, highestScale * 100.0f);
}

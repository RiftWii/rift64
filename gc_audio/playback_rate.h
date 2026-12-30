// SPDX-FileCopyrightText: 2026 RiftWii contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdio.h>

// The speed estimate is sampled every half second. Small differences near
// 50/60 Hz (including 59.94 Hz output) should not retune every note.
static inline float rift64_pitch_scale(int match_speed, float measured, float target)
{
	if (!match_speed || measured <= 0.0f || target <= 0.0f)
		return 1.0f;
	const float ratio = measured / target;
	return ratio >= 0.995f && ratio <= 1.005f ? 1.0f : ratio;
}

// A single late video sample often describes a stall that is already
// over. Wait for a second sample in the same direction before retuning
// for a small speed change. Large, deliberate speed changes take effect
// immediately, as does a return to full speed.
static inline float rift64_pitch_target(float previous, float current, int starved)
{
	if (current < 0.85f || current > 1.15f || (starved && current < 1.0f)) return current;
	if (current < 1.0f && previous < 1.0f) return current;
	if (current > 1.0f && previous > 1.0f) return current;
	return 1.0f;
}

#ifdef __cplusplus
extern "C" {
#endif
void rift64_audio_speed(float measured, float target);
void rift64_audio_report(FILE* output);
#ifdef __cplusplus
}
#endif

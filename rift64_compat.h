/**
 * Rift64 - rift64_compat.h
 * Copyright (C) 2026 RiftWii contributors
 *
 * Builds not64 with devkitPPC and libogc2 instead of devkitRice and
 * libogc-rice. The files that need it include it by name (marked
 * "Rift64: libogc2"): it fills in what libogc-rice adds and libogc2 doesn't
 * have, so the emulator's own code stays as upstream wrote it.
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
**/

#ifndef RIFT64_COMPAT_H
#define RIFT64_COMPAT_H

#ifndef _LANGUAGE_ASSEMBLY
#include <gccore.h>
#include <wiiuse/wpad.h>

/* Video: libogc-rice sets the GameCube's digital video aspect through its
 * I2C chip, which a Wii doesn't have; the 54 MHz pixel clock is a
 * GameCube component cable's. Nothing to do on a Wii. */
#ifndef VI_DISPLAY_BOTH
#define VI_DISPLAY_BOTH 0
#define VI_ASPECT_1_1 0x4
#define VI_ASPECT_3_4 0x2
static inline u32 VIDEO_SetAspectRatio(u32 display, u32 aspect) {
	(void)display;
	(void)aspect;
	return 0;
}
#endif
#ifndef VI_CLOCK_54MHZ
#define VI_CLOCK_54MHZ 0
#endif

/* libogc-rice names the GameCube pad's extra bits without the EX. */
#ifndef PAD_STICK_UP
#define PAD_STICK_LEFT PADEX_STICK_LEFT
#define PAD_STICK_RIGHT PADEX_STICK_RIGHT
#define PAD_STICK_DOWN PADEX_STICK_DOWN
#define PAD_STICK_UP PADEX_STICK_UP
#define PAD_SUBSTICK_LEFT PADEX_SUBSTICK_LEFT
#define PAD_SUBSTICK_RIGHT PADEX_SUBSTICK_RIGHT
#define PAD_SUBSTICK_DOWN PADEX_SUBSTICK_DOWN
#define PAD_SUBSTICK_UP PADEX_SUBSTICK_UP
#define PAD_ANALOG_A PADEX_ANALOG_A
#define PAD_ANALOG_B PADEX_ANALOG_B
#endif

/* The Wii's video interface has no 3D (stereo) mode or trap filter
 * switch in libogc2. */
#ifndef VI_STEREO
#define VI_STEREO 0
#endif
static inline void VIDEO_SetTrapFilter(bool on) { (void)on; }

#ifndef WPAD_FMT_BTNS_IR
#define WPAD_FMT_BTNS_IR WPAD_FMT_BTNS_ACC_IR
#endif

/* Controllers: libogc2's wiiuse has no Extenmote adapters (NES, SNES, N64
 * and GameCube pads on a Wii Remote) and no Wii U Pro Controller. Their
 * expansion types get numbers no Wii Remote reports, so those controllers
 * are never connected, and their data reads from a zeroed stand-in. */
#ifndef WPAD_EXP_GC
#define RIFT64_NO_EXTENMOTE 1
#define WPAD_EXP_NES 0x7E01
#define WPAD_EXP_SNES 0x7E02
#define WPAD_EXP_N64 0x7E03
#define WPAD_EXP_GC 0x7E04
#define WPAD_EXP_WIIUPRO 0x7E05
#define WPAD_NES_BUTTON_L 0
#define WPAD_SNES_BUTTON_L 0
#define WPAD_SNES_BUTTON_R 0
#define WPAD_GC_BUTTON_L 0
#define WPAD_GC_BUTTON_R 0
/* Their buttons: never pressed, as the controllers never connect. */
#define EXTENMOTE_GC_BUTTON_A 0
#define EXTENMOTE_GC_BUTTON_B 0
#define EXTENMOTE_GC_BUTTON_DOWN 0
#define EXTENMOTE_GC_BUTTON_L 0
#define EXTENMOTE_GC_BUTTON_LEFT 0
#define EXTENMOTE_GC_BUTTON_R 0
#define EXTENMOTE_GC_BUTTON_RIGHT 0
#define EXTENMOTE_GC_BUTTON_START 0
#define EXTENMOTE_GC_BUTTON_UP 0
#define EXTENMOTE_GC_BUTTON_X 0
#define EXTENMOTE_GC_BUTTON_Y 0
#define EXTENMOTE_GC_BUTTON_Z 0
#define EXTENMOTE_N64_BUTTON_A 0
#define EXTENMOTE_N64_BUTTON_B 0
#define EXTENMOTE_N64_BUTTON_C_DOWN 0
#define EXTENMOTE_N64_BUTTON_C_LEFT 0
#define EXTENMOTE_N64_BUTTON_C_RIGHT 0
#define EXTENMOTE_N64_BUTTON_C_UP 0
#define EXTENMOTE_N64_BUTTON_DOWN 0
#define EXTENMOTE_N64_BUTTON_L 0
#define EXTENMOTE_N64_BUTTON_LEFT 0
#define EXTENMOTE_N64_BUTTON_R 0
#define EXTENMOTE_N64_BUTTON_RIGHT 0
#define EXTENMOTE_N64_BUTTON_START 0
#define EXTENMOTE_N64_BUTTON_UP 0
#define EXTENMOTE_N64_BUTTON_Z 0
#define EXTENMOTE_NES_BUTTON_A 0
#define EXTENMOTE_NES_BUTTON_B 0
#define EXTENMOTE_NES_BUTTON_DOWN 0
#define EXTENMOTE_NES_BUTTON_LEFT 0
#define EXTENMOTE_NES_BUTTON_RIGHT 0
#define EXTENMOTE_NES_BUTTON_SELECT 0
#define EXTENMOTE_NES_BUTTON_START 0
#define EXTENMOTE_NES_BUTTON_UP 0
#define EXTENMOTE_SNES_BUTTON_A 0
#define EXTENMOTE_SNES_BUTTON_B 0
#define EXTENMOTE_SNES_BUTTON_DOWN 0
#define EXTENMOTE_SNES_BUTTON_L 0
#define EXTENMOTE_SNES_BUTTON_LEFT 0
#define EXTENMOTE_SNES_BUTTON_R 0
#define EXTENMOTE_SNES_BUTTON_RIGHT 0
#define EXTENMOTE_SNES_BUTTON_SELECT 0
#define EXTENMOTE_SNES_BUTTON_START 0
#define EXTENMOTE_SNES_BUTTON_UP 0
#define EXTENMOTE_SNES_BUTTON_X 0
#define EXTENMOTE_SNES_BUTTON_Y 0
#define WIIU_PRO_CTRL_BUTTON_DOWN 0
#define WIIU_PRO_CTRL_BUTTON_LEFT 0
#define WIIU_PRO_CTRL_BUTTON_LS 0
#define WIIU_PRO_CTRL_BUTTON_RIGHT 0
#define WIIU_PRO_CTRL_BUTTON_RS 0
#define WIIU_PRO_CTRL_BUTTON_UP 0
#define WPAD_GC_BUTTON_A 0
#define WPAD_GC_BUTTON_B 0
#define WPAD_GC_BUTTON_DOWN 0
#define WPAD_GC_BUTTON_LEFT 0
#define WPAD_GC_BUTTON_RIGHT 0
#define WPAD_GC_BUTTON_UP 0
#define WPAD_NES_BUTTON_A 0
#define WPAD_NES_BUTTON_B 0
#define WPAD_NES_BUTTON_DOWN 0
#define WPAD_NES_BUTTON_LEFT 0
#define WPAD_NES_BUTTON_RIGHT 0
#define WPAD_NES_BUTTON_UP 0
typedef struct { u32 btns; } extenmote_nes_t;
typedef struct { u32 btns; } extenmote_snes_t;
typedef struct { u32 btns; joystick_t js; } extenmote_n64_t;
typedef struct { u32 btns; joystick_t ljs, rjs; float l_shoulder, r_shoulder; } extenmote_gc_t;
typedef struct { u32 btns; joystick_t ljs, rjs; } wiiu_pro_ctrl_t;
struct rift64_no_expansion {
	extenmote_nes_t nes;
	extenmote_snes_t snes;
	extenmote_n64_t n64;
	extenmote_gc_t gc;
	wiiu_pro_ctrl_t wup;
};
extern struct rift64_no_expansion rift64_no_expansion;
#define RIFT64_EXP(wpad, member) (rift64_no_expansion.member)
#else
#define RIFT64_EXP(wpad, member) ((wpad)->exp.member)
#endif
/* Called before they are declared in a few of not64's C files, which
 * devkitRice's compiler let pass. */
#ifndef __cplusplus
void dynarec(unsigned int address);
void invalidate_func(unsigned int addr);
void InitTimer(void);
void invalid_code_set(int block_num, int value);
#endif
#endif /* _LANGUAGE_ASSEMBLY */

#endif /* RIFT64_COMPAT_H */

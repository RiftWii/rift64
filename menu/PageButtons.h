// SPDX-FileCopyrightText: 2026 RiftWii contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "../rift64_compat.h"
#include "../libgui/InputManager.h"

// Track held buttons even during a dialog so closing it cannot turn a page.
class PageButtons
{
public:
	int step()
	{
		int step = 0;
		for (int i = 0; i < 4; ++i)
		{
			const u16 gc = menu::Input::getInstance().gcButtonsHeld(i);
			const u16 pressed = gc & ~previousButtonsGC[i];
			previousButtonsGC[i] = gc;
			if (pressed & PAD_BUTTON_R) step = 1;
			if (pressed & PAD_BUTTON_L) step = -1;
	#ifdef HW_RVL
			const u32 held = WPAD_ButtonsHeld(i);
			const u32 down = held & ~previousButtonsWii[i];
			previousButtonsWii[i] = held;
			const int type = menu::Input::getInstance().getWpad()[i].exp.type;
			u32 right = WPAD_BUTTON_PLUS;
			u32 left = WPAD_BUTTON_MINUS;
			if (type == WPAD_EXP_CLASSIC || type == WPAD_EXP_WIIUPRO)
			{
				right = WPAD_CLASSIC_BUTTON_FULL_R | WPAD_CLASSIC_BUTTON_ZR;
				left = WPAD_CLASSIC_BUTTON_FULL_L | WPAD_CLASSIC_BUTTON_ZL;
			}
	#ifndef RIFT64_NO_EXTENMOTE
			else if (type == WPAD_EXP_SNES || type == WPAD_EXP_NES || type == WPAD_EXP_N64)
			{
				right = WPAD_SNES_BUTTON_R;
				left = WPAD_SNES_BUTTON_L;
			}
			else if (type == WPAD_EXP_GC)
			{
				right = WPAD_GC_BUTTON_R;
				left = WPAD_GC_BUTTON_L;
			}
	#endif
			if (down & right) step = 1;
			if (down & left) step = -1;
	#endif
		}
		return step;
	}

private:
	u16 previousButtonsGC[4] = {};
	u32 previousButtonsWii[4] = {};
};

/**
 * Wii64 - InputStatusBar.cpp
 * Copyright (C) 2009 sepp256
 *
 * Wii64 homepage: http://www.emulatemii.com
 * email address: sepp256@gmail.com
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

#include "../rift64_compat.h" /* Rift64: libogc2 */
#include "InputStatusBar.h"
#include "MenuSkin.h"
#include "GraphicsGX.h"
#include "IPLFont.h"
#include <gccore.h>
#include "../main/wii64config.h"

extern "C" {
#include "../gc_input/controller.h"
#include "../main/rom.h"
}

namespace menu {

InputStatusBar::InputStatusBar(float x, float y)
		: x(x),
		  y(y)
{
}

InputStatusBar::~InputStatusBar()
{
}

extern "C" BOOL hasLoadedROM;
extern "C" char autoSave;
extern "C" BOOL sramWritten;
extern "C" BOOL eepromWritten;
extern "C" BOOL mempakWritten;
extern "C" BOOL flashramWritten;

void InputStatusBar::drawComponent(Graphics& gfx)
{
	const int left = x;
	const int width = 224;
	const GXColor controllerColors[] = {
		{14, 100, 136, 255}, {154, 53, 45, 255}, {31, 105, 68, 255}, {123, 84, 12, 255},
	};
	IplFont& font = IplFont::getInstance();
	font.drawInit(skin::AccentInk);
	font.drawString(left, y, "CURRENT GAME", 0.65f, false);
	font.drawString(left, y + 114, "CONTROLLERS", 0.65f, false);
	gfx.enableScissor(left, y, width, 110);
	char buffer[51];
	int textY = y + 22;
	if(!hasLoadedROM)
	{
		font.drawInit(skin::Ink);
		sprintf(buffer,"No ROM loaded");
		IplFont::getInstance().drawString(left, (int) textY, buffer, 0.8, false);
	}
	else
	{
		font.drawInit(skin::Ink);
		snprintf(buffer, sizeof(buffer), "%s", ROM_SETTINGS.goodname);
		textY += 20*IplFont::getInstance().drawStringWrap(left, (int) textY, buffer, 0.8, false, width, 20);
		countrycodestring(ROM_HEADER.Country_code&0xFF, buffer);
		textY += 13;
		IplFont::getInstance().drawString(left, (int) textY, buffer, 0.7, false);
		if (autoSave)
			sprintf(buffer,"Autosave enabled");
		else if (!flashramWritten && !sramWritten && !eepromWritten && !mempakWritten)
			sprintf(buffer,"Nothing to save");
		else
			sprintf(buffer,"Game needs saving");
		textY += 25;
		IplFont::getInstance().drawString(left, (int) textY, buffer, 0.7, false);
	}
	gfx.disableScissor();
	//Update controller availability
	for (int i = 0; i < 4; i++)
	{
		const char* typeLabel = "--";
		GXColor statusInk = skin::MutedInk;
		switch (padType[i])
		{
		case PADTYPE_GAMECUBE:
			u32 type;
			type = SI_Probe((int)padAssign[i]);
			controller_GC.available[(int)padAssign[i]] = (type == SI_GC_CONTROLLER || type == SI_GC_WAVEBIRD || type == SI_GC_STEERING) ? 1 : 0;
			if (controller_GC.available[(int)padAssign[i]])
			{
				assign_controller(i, &controller_GC, (int)padAssign[i]);

				statusInk = controllerColors[i];
				typeLabel = "GC";
			}
			else
			{
				typeLabel = "GC";
			}
			break;
#ifdef HW_RVL
		case PADTYPE_WII:
			s32 err;
			err = WPAD_Probe((int)padAssign[i], &type);
			controller_ExtenmoteGC.available[(int)padAssign[i]] = (err == WPAD_ERR_NONE && type == WPAD_EXP_GC) ? 1 : 0;
			controller_ExtenmoteN64.available[(int)padAssign[i]] = (err == WPAD_ERR_NONE && type == WPAD_EXP_N64) ? 1 : 0;
			controller_ExtenmoteSNES.available[(int)padAssign[i]] = (err == WPAD_ERR_NONE && type == WPAD_EXP_SNES) ? 1 : 0;
			controller_ExtenmoteNES.available[(int)padAssign[i]] = (err == WPAD_ERR_NONE && type == WPAD_EXP_NES) ? 1 : 0;
			controller_WiiUPro.available[(int)padAssign[i]] = (err == WPAD_ERR_NONE && type == WPAD_EXP_WIIUPRO) ? 1 : 0;
			controller_Classic.available[(int)padAssign[i]] = (err == WPAD_ERR_NONE && type == WPAD_EXP_CLASSIC) ? 1 : 0;
			controller_WiimoteNunchuk.available[(int)padAssign[i]] = (err == WPAD_ERR_NONE && type == WPAD_EXP_NUNCHUK) ? 1 : 0;
			controller_Wiimote.available[(int)padAssign[i]] = (err == WPAD_ERR_NONE && type == WPAD_EXP_NONE) ? 1 : 0;
			if (controller_ExtenmoteGC.available[(int)padAssign[i]])
			{
				assign_controller(i, &controller_ExtenmoteGC, (int)padAssign[i]);

				statusInk = controllerColors[i];
				typeLabel = "GC";
			}
			else if (controller_ExtenmoteN64.available[(int)padAssign[i]])
			{
				assign_controller(i, &controller_ExtenmoteN64, (int)padAssign[i]);

				statusInk = controllerColors[i];
				typeLabel = "GC";
			}
			else if (controller_ExtenmoteSNES.available[(int)padAssign[i]])
			{
				assign_controller(i, &controller_ExtenmoteSNES, (int)padAssign[i]);

				statusInk = controllerColors[i];
				typeLabel = "CC";
			}
			else if (controller_ExtenmoteNES.available[(int)padAssign[i]])
			{
				assign_controller(i, &controller_ExtenmoteNES, (int)padAssign[i]);

				statusInk = controllerColors[i];
				typeLabel = "CC";
			}
			else if (controller_WiiUPro.available[(int)padAssign[i]])
			{
				assign_controller(i, &controller_WiiUPro, (int)padAssign[i]);

				statusInk = controllerColors[i];
				typeLabel = "Pro";
			}
			else if (controller_Classic.available[(int)padAssign[i]])
			{
				assign_controller(i, &controller_Classic, (int)padAssign[i]);

				statusInk = controllerColors[i];
				typeLabel = "CC";
			}
			else if (controller_WiimoteNunchuk.available[(int)padAssign[i]])
			{
				assign_controller(i, &controller_WiimoteNunchuk, (int)padAssign[i]);

				statusInk = controllerColors[i];
				typeLabel = "Wii+N";
			}
			else if (controller_Wiimote.available[(int)padAssign[i]])
			{
				assign_controller(i, &controller_Wiimote, (int)padAssign[i]);

				statusInk = controllerColors[i];
				typeLabel = "Wii";
			}
			else
			{
				typeLabel = "Wii";
			}
			break;
#endif
		default:
			typeLabel = "--";
//			sprintf (statusText, "Pad%d: None", i+1);
			break;
		}
		const int center = left + 23 + 54 * i;
		font.drawInit(statusInk);
		snprintf(buffer, sizeof(buffer), "P%d", i + 1);
		font.drawString(center, y + 140, buffer, 0.74f, true);
		if (static_cast<signed char>(padType[i]) != PADTYPE_NONE)
			snprintf(buffer, sizeof(buffer), "%s %d", typeLabel, padAssign[i] + 1);
		else
			snprintf(buffer, sizeof(buffer), "%s", typeLabel);
		font.drawString(center, y + 160, buffer, 0.62f, true);
	}
}

void InputStatusBar::updateTime(float deltaTime)
{
	//Overload in Component class
	//Add interpolator class & update here?
}

Component* InputStatusBar::updateFocus(int direction, int buttonsPressed)
{
	return NULL;
}

} //namespace menu 

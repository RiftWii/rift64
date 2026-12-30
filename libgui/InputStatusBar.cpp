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
#include "Image.h"
#include "IPLFont.h"
#include <gccore.h>
#include "../main/wii64config.h"

extern "C" {
#include "../gc_input/controller.h"
#include "../main/rom.h"
}

extern "C" {
extern unsigned char ControlEmptyTexture[];
extern unsigned char ControlGameCubeTexture[];
#ifdef HW_RVL
extern unsigned char ControlWiimoteTexture[];
extern unsigned char ControlWiimoteNunchukTexture[];
extern unsigned char ControlClassicTexture[];
extern unsigned char ControlWiiUProTexture[];
#endif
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
	const int width = 232;
	const int textLeft = left + 12;
	const int controllersTop = y + 113;
	const int iconWidth = 24;
	const int iconHeight = 32;
	static Image emptyIcon(ControlEmptyTexture, 48, 64, GX_TF_I4, GX_CLAMP, GX_CLAMP, GX_FALSE);
	static Image gameCubeIcon(ControlGameCubeTexture, 48, 64, GX_TF_I4, GX_CLAMP, GX_CLAMP, GX_FALSE);
#ifdef HW_RVL
	static Image wiimoteIcon(ControlWiimoteTexture, 48, 64, GX_TF_I4, GX_CLAMP, GX_CLAMP, GX_FALSE);
	static Image nunchukIcon(ControlWiimoteNunchukTexture, 48, 64, GX_TF_I4, GX_CLAMP, GX_CLAMP, GX_FALSE);
	static Image classicIcon(ControlClassicTexture, 48, 64, GX_TF_I4, GX_CLAMP, GX_CLAMP, GX_FALSE);
	static Image wiiUProIcon(ControlWiiUProTexture, 48, 64, GX_TF_I4, GX_CLAMP, GX_CLAMP, GX_FALSE);
#endif
	gfx.setTEV(GX_PASSCLR);
	gfx.enableBlending(true);
	skin::panel(gfx, left, y, width, 105);
	skin::panel(gfx, left, controllersTop, width, 73);

	IplFont& font = IplFont::getInstance();
	font.drawInit(skin::AccentInk);
	font.drawString(textLeft, y + 9, "CURRENT GAME", 0.65f, false);
	font.drawString(textLeft, controllersTop + 5, "CONTROLLERS", 0.65f, false);

	char buffer[51];
	font.drawInit(skin::Ink);
	if (!hasLoadedROM)
	{
		font.drawString(textLeft, y + 30, "No ROM loaded", 0.8f, false);
		font.drawInit(skin::MutedInk);
		font.drawString(textLeft, y + 54, "Put games in /rift64/roms", 0.70f, false);
		font.drawString(textLeft, y + 74, "on SD or USB to get started.", 0.70f, false);
	}
	else
	{
		const float titleScale = 0.8f;
		const int textWidth = width - 2 * (textLeft - left);
		snprintf(buffer, sizeof(buffer), "%s", ROM_SETTINGS.goodname);
		const int nameWidth = font.getStringWidth(buffer, titleScale);
		const float fittedScale = nameWidth > textWidth ? titleScale * textWidth / nameWidth : titleScale;
		font.drawString(textLeft, y + 29, buffer, fittedScale, false);

		countrycodestring(ROM_HEADER.Country_code & 0xFF, buffer);
		font.drawString(textLeft, y + 53, buffer, 0.7f, false);
		const char* saveStatus = "Nothing to save";
		if (autoSave)
			saveStatus = "Autosave enabled";
		else if (flashramWritten || sramWritten || eepromWritten || mempakWritten)
			saveStatus = "Game needs saving";
		font.drawString(textLeft, y + 74, saveStatus, 0.7f, false);
	}

	for (int i = 0; i < 4; ++i)
	{
		const virtualControllers_t& pad = virtualControllers[i];
		const bool connected = pad.control && pad.control->available[pad.number];
		Image* icon = &emptyIcon;
		if (pad.control == &controller_GC)
			icon = &gameCubeIcon;
#ifdef HW_RVL
		else if (pad.control == &controller_Classic || pad.control == &controller_ExtenmoteSNES ||
		         pad.control == &controller_ExtenmoteNES)
			icon = &classicIcon;
		else if (pad.control == &controller_ExtenmoteGC || pad.control == &controller_ExtenmoteN64)
			icon = &gameCubeIcon;
		else if (pad.control == &controller_WiiUPro)
			icon = &wiiUProIcon;
		else if (pad.control == &controller_WiimoteNunchuk)
			icon = &nunchukIcon;
		else if (pad.control == &controller_Wiimote)
			icon = &wiimoteIcon;
#endif
		const int center = left + width * (2 * i + 1) / 8;
		gfx.setTEV(GX_MODULATE);
		gfx.setColor(connected ? skin::PlayerInk[i] : skin::MutedInk);
		icon->activateImage(GX_TEXMAP0);
		gfx.drawImage(0, center - iconWidth / 2, controllersTop + 20, iconWidth, iconHeight, 0, 1, 0, 1);

		font.drawInit(skin::PlayerInk[i]);
		snprintf(buffer, sizeof(buffer), "P%d", i + 1);
		font.drawString(center, controllersTop + 61, buffer, 0.68f, true);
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

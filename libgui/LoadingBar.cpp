/**
 * Wii64 - LoadingBar.cpp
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

#include "LoadingBar.h"
#include "GraphicsGX.h"
#include "MenuSkin.h"
#include "CursorManager.h"
#include "FocusManager.h"
#include "IPLFont.h"
#include <stdio.h>
#include <debug.h>

namespace menu {

#define LOADINGBAR_TEXT_WIDTH 100
char loadingBarText[LOADINGBAR_TEXT_WIDTH];

LoadingBar::LoadingBar()
		: loadingBarActive(false),
		  currentCursorFrame(0),
		  currentFocusFrame(0),
		  percentComplete(0.0f)
{

	showFrame();

}

LoadingBar::~LoadingBar()
{
}

void LoadingBar::showBar(float percent, const char* string)
{
	loadingBarActive = true;
	currentCursorFrame = Cursor::getInstance().getCurrentFrame();
	Cursor::getInstance().setCurrentFrame(NULL);
	currentFocusFrame = Focus::getInstance().getCurrentFrame();
	Focus::getInstance().setCurrentFrame(NULL);
	percentComplete = percent;
	memset(loadingBarText, 0, LOADINGBAR_TEXT_WIDTH);
	strncpy(loadingBarText, string, LOADINGBAR_TEXT_WIDTH - 1);

	menu::Gui::getInstance().draw();

	loadingBarActive = false;
	if (currentCursorFrame) Cursor::getInstance().setCurrentFrame(currentCursorFrame);
	currentCursorFrame = NULL;
	if (currentFocusFrame) Focus::getInstance().setCurrentFrame(currentFocusFrame);
	currentFocusFrame = NULL;
}

bool LoadingBar::getActive()
{
	return loadingBarActive;
}

void LoadingBar::drawLoadingBar(Graphics& gfx)
{
	gfx.enableBlending(true);
	gfx.setTEV(GX_PASSCLR);
	gfx.setDepth(-10.0f);
	gfx.newModelView();
	gfx.loadModelView();
	gfx.loadOrthographic();

	skin::dimContent(gfx);
	skin::panel(gfx, 92, 170, 456, 138);

	const GXColor track = {207, 219, 233, 255};
	const float progress = std::max(0.0f, std::min(1.0f, percentComplete));
	gfx.fillRoundedRect(116, 256, 408, 16, 8, track, track);
	gfx.fillRoundedRect(116, 256, 408 * progress, 16, 8, skin::BlueTop, skin::BlueBottom);

	IplFont& font = IplFont::getInstance();
	const int textWidth = font.getStringWidth(loadingBarText, 0.9f);
	const float scale = textWidth > 408 ? 0.9f * 408 / textWidth : 0.9f;
	font.drawInit(skin::Ink);
	font.drawString(320, 224, loadingBarText, scale, true);
}

extern "C" {
	void LoadingBar_showBar(float percent, const char* string);
}

void LoadingBar_showBar(float percent, const char* string)
{
	LoadingBar::getInstance().showBar(percent, string);
}

} //namespace menu 

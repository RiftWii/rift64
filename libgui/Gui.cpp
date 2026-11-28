/**
 * Wii64 - Gui.cpp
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

#include "Gui.h"
#include "IPLFont.h"
#include "InputManager.h"
#include "CursorManager.h"
#include "FocusManager.h"
#include "MessageBox.h"
#include "LoadingBar.h"
#include "MenuSkin.h"
#include <unistd.h>
#include "../main/wii64config.h"

extern "C" {
#include "../gc_input/controller.h"
#ifdef WII
#include <di/di.h>
#endif 
}

extern char shutdown;
extern "C" void rift64_return_to_riftwii(void);

namespace menu {

Gui::Gui()
	: screenTitle("Rift64"), screenHasBack(false), fade(9)
{
	menuLogo = new Logo();
	menuLogo->setLocation(162.0, 154.0, -130.0);
	menuLogo->setSize(1.85f);
	menuLogo->setVisible(true);
}

Gui::~Gui()
{
	delete menuLogo;
	delete gfx;
}

void Gui::setVmode(GXRModeObj *vmode)
{
	gfx = new Graphics(vmode);
	IplFont::getInstance().setVmode(vmode);
}

void Gui::addFrame(Frame *frame)
{
	frameList.push_back(frame);
}

void Gui::removeFrame(Frame *frame)
{
	frameList.erase(std::remove(frameList.begin(),frameList.end(),frame),frameList.end());
}

void Gui::draw()
{
//	printf("Gui draw\n");
	Input::getInstance().refreshInput();
	Cursor::getInstance().updateCursor();
	Focus::getInstance().updateFocus();
	if(padAutoAssign) auto_assign_controllers();
	//Update time??
	//Get graphics framework and pass to Frame draw fns?
	gfx->drawInit();
	drawBackground();
	FrameList::const_iterator iteration;
	for (iteration = frameList.begin(); iteration != frameList.end(); iteration++)
	{
		(*iteration)->drawChildren(*gfx);
	}
	if (!screenHasBack) menuLogo->draw(*gfx);
	MessageBox& message = MessageBox::getInstance();
	LoadingBar& loading = LoadingBar::getInstance();
	const bool modal = Focus::getInstance().getCurrentFrame() == &message;
	if (!loading.getActive()) drawPrompts(screenHasBack || modal);
	if (message.getActive()) message.drawMessageBox(*gfx);
	if (loading.getActive()) loading.drawLoadingBar(*gfx);
	Cursor::getInstance().drawCursor(*gfx);

#ifdef RIFT64_TEST_RETURN
	// Test build only (make RIFT64_TEST_RETURN=1): presses Return to RiftWii
	// by itself two seconds in, for Dolphin runs without a controller.
	static int rift64TestFrames = 0;
	if(!shutdown && ++rift64TestFrames == 120) shutdown = 3;
#endif
	if(shutdown)
	{
		Cursor::getInstance().setFreezeAction(true);
		Focus::getInstance().setFreezeAction(true);
		gfx->enableBlending(true);
		gfx->setTEV(GX_PASSCLR);
		gfx->setDepth(-10.0f);
		gfx->newModelView();
		gfx->loadModelView();
		gfx->loadOrthographic();

		gfx->setColor((GXColor){0, 0, 0, fade});
		if(screenMode)	gfx->fillRect(-104, 0, 848, 480);
		else			gfx->fillRect(0, 0, 640, 480);
		
		if(fade == 255)
		{
			VIDEO_SetBlack(true);
			VIDEO_Flush();
		 	VIDEO_WaitForFlush();
			if(shutdown==3)	//Rift64: Return to RiftWii; goes on to the loader only if it can't
				rift64_return_to_riftwii();
			if(shutdown==1)	//Power off System
				SYS_ResetSystem(SYS_POWEROFF, 0, 0);
			else			//Return to Loader
				_exit(EXIT_SUCCESS);
		}

		char increment = 3;
		fade = fade +increment > 255 ? 255 : fade + increment;
	}

	gfx->swapBuffers();
}

void Gui::setScreenTitle(const char* title, bool hasBack)
{
	screenTitle = title;
	screenHasBack = hasBack;
}

void Gui::drawBackground()
{
	const int left = screenMode ? -104 : 0;
	const int width = screenMode ? 848 : 640;
	GXColor background[] = {{250, 252, 254, 255}, {250, 252, 254, 255},
	                        {221, 230, 240, 255}, {221, 230, 240, 255}};
	gfx->setTEV(GX_PASSCLR);
	gfx->enableBlending(false);
	gfx->setColor(background);
	gfx->fillRect(left, 0, width, 480);

	// Keep the bands full bleed, but anchor all text to the 640-wide safe area.
	gfx->setColor((GXColor){239, 244, 249, 255});
	gfx->fillRect(left, 0, width, 66);
	gfx->setColor((GXColor){226, 234, 243, 255});
	gfx->fillRect(left, 430, width, 50);
	gfx->enableBlending(true);
	gfx->setColor((GXColor){163, 181, 201, 32});
	for (int y = 72; y < 430; y += 4)
		gfx->fillRect(left, y, width, 1);
	gfx->setColor(skin::BlueTop);
	gfx->fillRect(left, 66, width, 2);
	gfx->fillRect(left, 430, width, 2);

	IplFont& font = IplFont::getInstance();
	font.drawInit(skin::Ink);
	font.drawString(48, 30, screenTitle, 1.15f, false);
	if (screenHasBack)
	{
		font.drawInit(skin::AccentInk);
		font.drawString(562, 43, "Rift64", 0.7f, true);
	}
}

void Gui::drawPrompts(bool hasBack)
{
	const int selectX = hasBack ? 425 : 512;
	const int backX = 524;
	gfx->setTEV(GX_PASSCLR);
	gfx->enableBlending(true);
	gfx->fillRoundedRect(selectX, 436, 19, 19, 9, skin::BlueTop, skin::BlueBottom);
	if (hasBack)
		gfx->fillRoundedRect(backX, 436, 19, 19, 9, skin::MutedInk, skin::Ink);

	IplFont& font = IplFont::getInstance();
	font.drawInit(skin::White);
	font.drawString(selectX + 9, 445, "A", 0.64f, true);
	if (hasBack) font.drawString(backX + 9, 445, "B", 0.64f, true);
	font.drawInit(skin::Ink);
	font.drawString(selectX + 25, 437, "Select", 0.76f, false);
	if (hasBack) font.drawString(backX + 25, 437, "Back", 0.76f, false);
}

} //namespace menu 

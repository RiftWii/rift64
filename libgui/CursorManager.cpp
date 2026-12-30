/**
 * Wii64 - CursorManager.cpp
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

#include "../rift64_compat.h"
#include "CursorManager.h"
#include "InputManager.h"
#include "FocusManager.h"
#include "GraphicsGX.h"
#include "Frame.h"
#include "MenuSkin.h"
#include "../main/wii64config.h"

namespace menu {

Cursor::Cursor()
		: currentFrame(0),
		  cursorList(0),
		  cursorX(0.0f),
		  cursorY(0.0f),
		  cursorRot(0.0f),
		  imageCenterX(12.0f),
		  imageCenterY(4.0f),
		  foundComponent(0),
		  hoverOverComponent(0),
		  pressed(false),
		  frameSwitch(true),
		  clearInput(true),
		  freezeAction(false),
		  buttonsPressed(0),
		  activeChan(-1)
{
}

Cursor::~Cursor()
{
}

void Cursor::updateCursor()
{
	if (hoverOverComponent) hoverOverComponent->setFocus(false);
	hoverOverComponent = NULL;
	if(frameSwitch) 
	{
		setCursorFocus(NULL);
		clearInput = true;
		frameSwitch = false;
	}

#ifdef HW_RVL
	WPADData* wiiPad = Input::getInstance().getWpad();
	// A Wii Remote left pointing at the TV must not swallow a GameCube
	// or Classic Controller press. Resume pointing after deliberate motion.
	bool navigating = false;
	for (int i = 0; i < 4; ++i)
	{
		const u32 gc = Input::getInstance().gcButtonsHeld(i);
		const u32 wii = WPAD_ButtonsHeld(i);
		if (gc & (PAD_BUTTON_A | PAD_BUTTON_B | PAD_BUTTON_UP | PAD_BUTTON_DOWN |
		          PAD_BUTTON_LEFT | PAD_BUTTON_RIGHT | PAD_BUTTON_L | PAD_BUTTON_R))
			navigating = true;
		if (wii & (WPAD_BUTTON_UP | WPAD_BUTTON_DOWN | WPAD_BUTTON_LEFT | WPAD_BUTTON_RIGHT))
			navigating = true;
		if ((wiiPad[i].exp.type == WPAD_EXP_CLASSIC || wiiPad[i].exp.type == WPAD_EXP_WIIUPRO) &&
		    (wii & (WPAD_CLASSIC_BUTTON_A | WPAD_CLASSIC_BUTTON_B |
		            WPAD_CLASSIC_BUTTON_UP | WPAD_CLASSIC_BUTTON_DOWN |
		            WPAD_CLASSIC_BUTTON_LEFT | WPAD_CLASSIC_BUTTON_RIGHT |
		            WPAD_CLASSIC_BUTTON_FULL_L | WPAD_CLASSIC_BUTTON_FULL_R |
		            WPAD_CLASSIC_BUTTON_ZL | WPAD_CLASSIC_BUTTON_ZR)))
			navigating = true;
	}
	for (int i = 0; i < 4; i++)
	{
	//cycle through all 4 wiimotes
	//take first one pointing at screen
	//if (aimed at screen): set cursorX, cursorY, cursorRot, clear focusActive
		if (!wiiPad[i].ir.valid || wiiPad[i].err != WPAD_ERR_NONE)
		{
			pointerPaused[i] = false;
			continue;
		}
		if (navigating)
		{
			pointerPaused[i] = true;
			pausedX[i] = wiiPad[i].ir.x;
			pausedY[i] = wiiPad[i].ir.y;
			continue;
		}
		if (pointerPaused[i])
		{
			const float dx = wiiPad[i].ir.x - pausedX[i];
			const float dy = wiiPad[i].ir.y - pausedY[i];
			if (dx * dx + dy * dy < 16 * 16) continue;
			pointerPaused[i] = false;
		}
		{
			if(activeChan != i)
			{
				//clear previous cursor state here
				previousButtonsPressed[i] = wiiPad[i].btns_h;
				activeChan = i;
//				clearInput = false;
			}
			else
			{
				if(clearInput) 
				{
					previousButtonsPressed[i] = wiiPad[i].btns_h;
				}
				clearInput = false;
			}
			if(screenMode)	cursorX = wiiPad[i].ir.x*848/640 - 104;
			else			cursorX = wiiPad[i].ir.x;
			cursorY = wiiPad[i].ir.y; 
			cursorRot = wiiPad[i].ir.angle;
			buttonsPressed = (wiiPad[i].btns_h ^ previousButtonsPressed[i]) & wiiPad[i].btns_h;
			previousButtonsPressed[i] = wiiPad[i].btns_h;
			pressed = (wiiPad[i].btns_h & (WPAD_BUTTON_A | WPAD_BUTTON_B)) ? true : false;
			Focus::getInstance().setFocusActive(false);
			if (hoverOverComponent) 
			{
				hoverOverComponent->setFocus(false);
				hoverOverComponent = NULL;
			}
			std::vector<CursorEntry>::iterator iteration;
			for (iteration = cursorList.begin(); iteration != cursorList.end(); iteration++)
			{
				if(	currentFrame == (*iteration).frame && (*iteration).comp->isVisible() &&
					(cursorX > (*iteration).xRange[0]) && (cursorX < (*iteration).xRange[1]) &&
					(cursorY > (*iteration).yRange[0]) && (cursorY < (*iteration).yRange[1]))
				{
					setCursorFocus((*iteration).comp);
					break;
				}
			}
			if (!hoverOverComponent) setCursorFocus(currentFrame);
			return;
		}
	}
#endif
	//if not: clear cursorX, cursorY, cursorRot, set focusActive
	cursorX = cursorY = cursorRot = 0.0f;
	setCursorFocus(NULL);
	Focus::getInstance().setFocusActive(true);
	activeChan = -1;
}

void Cursor::setCursorFocus(Component* component)
{
	int buttonsDown = 0;
	int focusDirection = 0;
	Component* newHoverOverComponent = NULL;

#ifdef HW_RVL
	if (buttonsPressed & WPAD_BUTTON_A) buttonsDown |= Focus::ACTION_SELECT;
	if (buttonsPressed & WPAD_BUTTON_B) buttonsDown |= Focus::ACTION_BACK;
#endif
	if (freezeAction) buttonsDown = 0;
	if (component) newHoverOverComponent = component->updateFocus(focusDirection,buttonsDown);
	if (newHoverOverComponent) 
	{
		if (hoverOverComponent) hoverOverComponent->setFocus(false);
		hoverOverComponent = newHoverOverComponent;
	}

}

void Cursor::drawCursor(Graphics& gfx)
{
	if(cursorX > 0.0f || cursorY > 0.0f)
	{
		gfx.enableBlending(true);
		gfx.setTEV(GX_PASSCLR);

		gfx.setDepth(-10.0f);
		gfx.newModelView();
		gfx.rotate(cursorRot);
		gfx.translate(-imageCenterX, -imageCenterY, 0.0f);
		gfx.translateApply(cursorX, cursorY, 0.0f);
		gfx.loadModelView();
		gfx.loadOrthographic();

		const float x = imageCenterX;
		const float y = imageCenterY;
		gfx.setColor(skin::Ink);
		gfx.fillTriangle(x, y, x + 3, y + 28, x + 23, y + 17);
		gfx.setColor(pressed ? skin::BlueTop : skin::White);
		gfx.fillTriangle(x + 2, y + 4, x + 5, y + 24, x + 19, y + 16);
	}

}

void Cursor::addComponent(Frame* parentFrame, Component* component, float x1, float x2, float y1, float y2)
{
	CursorEntry entry;
	entry.frame = parentFrame;
	entry.comp = component;
	entry.xRange[0] = x1;
	entry.xRange[1] = x2;
	entry.yRange[0] = y1;
	entry.yRange[1] = y2;
	cursorList.push_back(entry);
}

void Cursor::removeComponent(Frame* parentFrame, Component* component)
{
	std::vector<CursorEntry>::iterator iter;

	for(iter = cursorList.begin(); iter != cursorList.end(); ++iter)
	{
		if((*iter).frame == parentFrame && (*iter).comp == component)
		{
			cursorList.erase(iter);
			break;
		}
	}
}

void Cursor::setCurrentFrame(Frame* frame)
{
	currentFrame = frame;
	frameSwitch = true;
}

Frame* Cursor::getCurrentFrame()
{
	return currentFrame;
}

void Cursor::clearInputData()
{
	clearInput = true;
}

void Cursor::clearCursorFocus()
{
	if (hoverOverComponent) hoverOverComponent->setFocus(false);
	cursorX = cursorY = 0.0f;
}

void Cursor::setFreezeAction(bool freeze)
{
	freezeAction = freeze;
}

} //namespace menu 

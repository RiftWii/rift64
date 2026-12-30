/**
 * Wii64 - MessageBox.cpp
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

#include "MessageBox.h"
#include "../riftwii/qrcode.hpp"
#include "GraphicsGX.h"
#include "MenuSkin.h"
#include "Button.h"
#include "CursorManager.h"
#include "FocusManager.h"
#include "InputManager.h"
#include "IPLFont.h"

namespace menu {

void Func_MessageBoxOK();
void Func_MessageBoxCancel();

#define NUM_FRAME_BUTTONS 3
#define FRAME_BUTTONS messageBoxButtons
#define FRAME_STRINGS messageBoxStrings

static char FRAME_STRINGS[2][7] =
	{ "OK",
	  "Cancel"};

#define MESSAGEBOX_TEXT_WIDTH 512
char messageBoxText[MESSAGEBOX_TEXT_WIDTH];

struct ButtonInfo
{
	menu::Button	*button;
	int				buttonStyle;
	char*			buttonString;
	float			x;
	float			y;
	float			width;
	float			height;
	int				focusUp;
	int				focusDown;
	int				focusLeft;
	int				focusRight;
	ButtonFunc		clickedFunc;
	ButtonFunc		returnFunc;
} FRAME_BUTTONS[NUM_FRAME_BUTTONS] =
{ //	button	buttonStyle	buttonString		x		y		width	height	Up	Dwn	Lft	Rt	clickFunc				returnFunc
	{	NULL,	BTN_A_NRM,	FRAME_STRINGS[0],	244.0,	350.0,	152.0,	44.0,	-1,	-1,	-1,	-1,	Func_MessageBoxCancel,	Func_MessageBoxCancel }, // OK
	{	NULL,	BTN_A_NRM,	FRAME_STRINGS[0],	160.0,	350.0,	152.0,	44.0,	-1,	-1,	 2,	 2,	Func_MessageBoxOK,		Func_MessageBoxCancel }, // OK (OK/Cancel)
	{	NULL,	BTN_A_NRM,	FRAME_STRINGS[1],	328.0,	350.0,	152.0,	44.0,	-1,	-1,	 1,	 1,	Func_MessageBoxCancel,	Func_MessageBoxCancel }, // Cancel (OK/Cancel)
};

MessageBox::MessageBox()
		: messageBoxActive(false),
		  currentCursorFrame(0),
		  currentFocusFrame(0),
		  returnValue(0)
{

	for (int i = 0; i < NUM_FRAME_BUTTONS; i++)
		FRAME_BUTTONS[i].button = new menu::Button(FRAME_BUTTONS[i].buttonStyle, &FRAME_BUTTONS[i].buttonString, 
										FRAME_BUTTONS[i].x, FRAME_BUTTONS[i].y, 
										FRAME_BUTTONS[i].width, FRAME_BUTTONS[i].height);

	for (int i = 0; i < NUM_FRAME_BUTTONS; i++)
	{
		if (FRAME_BUTTONS[i].focusUp != -1) FRAME_BUTTONS[i].button->setNextFocus(Focus::DIRECTION_UP, FRAME_BUTTONS[FRAME_BUTTONS[i].focusUp].button);
		if (FRAME_BUTTONS[i].focusDown != -1) FRAME_BUTTONS[i].button->setNextFocus(Focus::DIRECTION_DOWN, FRAME_BUTTONS[FRAME_BUTTONS[i].focusDown].button);
		if (FRAME_BUTTONS[i].focusLeft != -1) FRAME_BUTTONS[i].button->setNextFocus(Focus::DIRECTION_LEFT, FRAME_BUTTONS[FRAME_BUTTONS[i].focusLeft].button);
		if (FRAME_BUTTONS[i].focusRight != -1) FRAME_BUTTONS[i].button->setNextFocus(Focus::DIRECTION_RIGHT, FRAME_BUTTONS[FRAME_BUTTONS[i].focusRight].button);
		FRAME_BUTTONS[i].button->setActive(true);
		if (FRAME_BUTTONS[i].clickedFunc) FRAME_BUTTONS[i].button->setClicked(FRAME_BUTTONS[i].clickedFunc);
		if (FRAME_BUTTONS[i].returnFunc) FRAME_BUTTONS[i].button->setReturn(FRAME_BUTTONS[i].returnFunc);
		add(FRAME_BUTTONS[i].button);
		Cursor::getInstance().addComponent(this, FRAME_BUTTONS[i].button, FRAME_BUTTONS[i].x, 
												FRAME_BUTTONS[i].x+FRAME_BUTTONS[i].width, FRAME_BUTTONS[i].y, 
												FRAME_BUTTONS[i].y+FRAME_BUTTONS[i].height);
	}

	setDefaultFocus(FRAME_BUTTONS[0].button);
	setBackFunc(Func_MessageBoxCancel);
	setEnabled(true);

	showFrame();

}

MessageBox::~MessageBox()
{
	for (int i = 0; i < NUM_FRAME_BUTTONS; i++)
	{
		Cursor::getInstance().removeComponent(this, FRAME_BUTTONS[i].button);
		delete FRAME_BUTTONS[i].button;
	}
}

void MessageBox::setMessage(const char* string, const riftwii::QrCode* code)
{
	qr = code;
	if (messageFade > 0.0f) messageFade = 0.0f;
	messageBoxActive = true;
	FRAME_BUTTONS[0].button->setVisible(true);
	FRAME_BUTTONS[0].button->setActive(true);
	FRAME_BUTTONS[1].button->setVisible(false);
	FRAME_BUTTONS[1].button->setActive(false);
	FRAME_BUTTONS[2].button->setVisible(false);
	FRAME_BUTTONS[2].button->setActive(false);
	setDefaultFocus(FRAME_BUTTONS[0].button);

	currentCursorFrame = Cursor::getInstance().getCurrentFrame();
	Cursor::getInstance().setCurrentFrame(this);
	currentFocusFrame = Focus::getInstance().getCurrentFrame();
	Focus::getInstance().setCurrentFrame(this);
	memset(messageBoxText, 0, MESSAGEBOX_TEXT_WIDTH);
	strncpy(messageBoxText, string, MESSAGEBOX_TEXT_WIDTH - 1);

	while (messageBoxActive)
		menu::Gui::getInstance().draw();
//	Input::getInstance().clearInputData();
}

int MessageBox::askMessage(const char* string, const char* confirm)
{
	FRAME_BUTTONS[1].buttonString = const_cast<char*>(confirm);
	if (messageFade > 0.0f) messageFade = 0.0f;
	messageBoxActive = true;
	FRAME_BUTTONS[0].button->setVisible(false);
	FRAME_BUTTONS[0].button->setActive(false);
	FRAME_BUTTONS[1].button->setVisible(true);
	FRAME_BUTTONS[1].button->setActive(true);
	FRAME_BUTTONS[2].button->setVisible(true);
	FRAME_BUTTONS[2].button->setActive(true);
	setDefaultFocus(FRAME_BUTTONS[2].button);

	currentCursorFrame = Cursor::getInstance().getCurrentFrame();
	Cursor::getInstance().setCurrentFrame(this);
	currentFocusFrame = Focus::getInstance().getCurrentFrame();
	Focus::getInstance().setCurrentFrame(this);
	memset(messageBoxText, 0, MESSAGEBOX_TEXT_WIDTH);
	strncpy(messageBoxText, string, MESSAGEBOX_TEXT_WIDTH - 1);

	setReturnValue(0);
	while (messageBoxActive)
		menu::Gui::getInstance().draw();
//	Input::getInstance().clearInputData();
	return getReturnValue();
}

void MessageBox::fadeMessage(const char* string)
{
	messageBoxActive = true;
	FRAME_BUTTONS[0].button->setVisible(false);
	FRAME_BUTTONS[0].button->setActive(false);
	FRAME_BUTTONS[1].button->setVisible(false);
	FRAME_BUTTONS[1].button->setActive(false);
	FRAME_BUTTONS[2].button->setVisible(false);
	FRAME_BUTTONS[2].button->setActive(false);
	setDefaultFocus(this);

//	currentCursorFrame = Cursor::getInstance().getCurrentFrame();
//	Cursor::getInstance().setCurrentFrame(this);
//	currentFocusFrame = Focus::getInstance().getCurrentFrame();
//	Focus::getInstance().setCurrentFrame(this);
	memset(messageBoxText, 0, MESSAGEBOX_TEXT_WIDTH);
	strncpy(messageBoxText, string, MESSAGEBOX_TEXT_WIDTH - 1);

	messageFade = 1.0f;

//	while (messageBoxActive)
//		menu::Gui::getInstance().draw();
//	Input::getInstance().clearInputData();
}

void MessageBox::setReturnValue(int returnVal)
{
	returnValue = returnVal;
}

int MessageBox::getReturnValue()
{
	return returnValue;
}

void MessageBox::deactivate()
{
	qr = nullptr;
	messageBoxActive = false;
	if (currentCursorFrame) Cursor::getInstance().setCurrentFrame(currentCursorFrame);
	currentCursorFrame = NULL;
	Focus::getInstance().clearPrimaryFocus();
	if (currentFocusFrame) Focus::getInstance().setCurrentFrame(currentFocusFrame);
	currentFocusFrame = NULL;
}

bool MessageBox::getActive()
{
	return messageBoxActive;
}

void MessageBox::drawMessageBox(Graphics& gfx)
{
	const bool fading = messageFade > 0.0f;
	GXColor ink = skin::Ink;
	if (fading)
	{
		ink.a = u8(255 * messageFade);
		messageFade -= 0.01f;
		if (messageFade <= 0.0f) messageBoxActive = false;
	}

	gfx.enableBlending(true);
	gfx.setTEV(GX_PASSCLR);
	gfx.setDepth(-10.0f);
	gfx.newModelView();
	gfx.loadModelView();
	gfx.loadOrthographic();

	const int maxLines = fading ? 10 : 16;
	int lineStart[16];
	int lineEnd[16];
	int numLines = 0;
	int start = 0;
	for (int index = 0; numLines < maxLines; ++index)
	{
		const char character = messageBoxText[index];
		if (character != '\n' && character != '\0') continue;
		lineStart[numLines] = start;
		lineEnd[numLines] = index;
		++numLines;
		if (character == '\0' || messageBoxText[index + 1] == '\0') break;
		start = index + 1;
	}

	const bool compact = numLines <= 3;
	const int lineSpacing = fading ? (compact ? 26 : 13) : (numLines > 13 ? 15 : 20);
	const int panelHeight = qr ? 346 : (fading ? 152 : 108 + numLines * lineSpacing);
	const int panelTop = 248 - panelHeight / 2;
	const int buttonY = panelTop + panelHeight - 60;
	const int textCenter = qr ? panelTop + 231 : (fading ? 248 : (panelTop + buttonY) / 2);

	if (!fading)
	{
		skin::dimContent(gfx);
		// Keep the pointer targets aligned when the panel changes height.
		if (FRAME_BUTTONS[0].y != buttonY)
		{
			Cursor& cursor = Cursor::getInstance();
			for (ButtonInfo& item : FRAME_BUTTONS)
			{
				item.y = buttonY;
				item.button->setPosition(item.x, item.y);
				cursor.removeComponent(this, item.button);
				cursor.addComponent(this, item.button, item.x, item.x + item.width,
				                    item.y, item.y + item.height);
			}
		}
	}
	skin::panel(gfx, 56, panelTop, 528, panelHeight, ink.a);

	if (qr)
	{
		// Four white modules on every side keep the code easy to scan.
		const int module = 4;
		const int side = (qr->size + 8) * module;
		const int x = 320 - side / 2;
		const int y = panelTop + 99 - side / 2;
		gfx.setColor(skin::White);
		gfx.fillRect(x, y, side, side);
		gfx.setColor((GXColor){0, 0, 0, 255});
		for (int row = 0; row < qr->size; ++row)
			for (int col = 0; col < qr->size; ++col)
				if (qr->at(col, row))
					gfx.fillRect(x + (col + 4) * module, y + (row + 4) * module, module, module);
	}

	const float baseScale = qr ? 0.85f : (compact ? 0.98f : (fading ? 0.62f : 0.82f));
	char tempStr[256];
	IplFont& font = IplFont::getInstance();
	font.drawInit(ink);
	for (int i = 0; i < numLines; i++)
	{
		const int heightOffset = lineSpacing * (2 * i - numLines + 1) / 2;
		const int numChar = std::min(lineEnd[i] - lineStart[i], 255);
		memcpy(tempStr, messageBoxText + lineStart[i], numChar);
		tempStr[numChar] = '\0';
		const int textWidth = font.getStringWidth(tempStr, baseScale);
		const float scale = textWidth > 480 ? baseScale * 480 / textWidth : baseScale;
		font.drawString(320, textCenter + heightOffset, tempStr, scale, true);
	}

	drawChildren(gfx);

}

void Func_MessageBoxOK()
{
	MessageBox::getInstance().setReturnValue(1);
	MessageBox::getInstance().deactivate();
}

void Func_MessageBoxCancel()
{
	MessageBox::getInstance().deactivate();
}

} //namespace menu 

/**
 * Wii64 - Button.cpp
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

#include "Button.h"
#include "MenuSkin.h"
#include "GraphicsGX.h"
#include "IPLFont.h"
#include "FocusManager.h"
#include <math.h>

namespace menu {

Button::Button(int, char** label, float x, float y, float width, float height)
		: active(false),
		  selected(false),
		  buttonText(label),
		  caption(NULL),
		  labelMode(LABEL_CENTER),
		  labelScissor(0),
		  StartTime(0),
		  x(x),
		  y(y),
		  width(width),
		  height(height),
		  fontSize(1.0),
		  labelColor(skin::Ink),
		  clickedFunc(0),
		  returnFunc(0)
{
	setType(TYPE_BUTTON);
}

Button::~Button()
{
}

void Button::setPosition(float x, float y)
{
	this->x = x;
	this->y = y;
}

void Button::setActive(bool activeBool)
{
	active = activeBool;
}

bool Button::getActive()
{
	return active;
}

void Button::setSelected(bool selectedBool)
{
	selected = selectedBool;
}

void Button::setReturn(ButtonFunc newReturnFunc)
{
	returnFunc = newReturnFunc;
}

void Button::doReturn()
{
	if (returnFunc) returnFunc();
}

void Button::setClicked(ButtonFunc newClickedFunc)
{
	clickedFunc = newClickedFunc;
}

void Button::doClicked()
{
	if (clickedFunc) clickedFunc();
}

void Button::setText(char** strPtr)
{
	buttonText = strPtr;
}

void Button::setFontSize(float size)
{
	fontSize = size;
}

#include <ogc/timesupp.h>

void Button::setLabelMode(int mode)
{
	labelMode = mode;
	if(labelMode >= LABEL_SCROLL) StartTime = ticks_to_microsecs(gettick());
}

void Button::setLabelScissor(int scissor)
{
	labelScissor = scissor;
}

#define SCROLL_PERIOD 4.0f

void Button::drawComponent(Graphics& gfx)
{
	if (!active && buttonText && *buttonText && !**buttonText) return;

	gfx.enableBlending(true);
	gfx.setTEV(GX_PASSCLR);
	gfx.setDepth(-10.0f);
	gfx.newModelView();
	gfx.loadModelView();
	gfx.loadOrthographic();

	const bool focused = active && getFocus();
	skin::card(gfx, x, y, width, height, focused, selected, active);

	if (caption)
	{
		IplFont& font = IplFont::getInstance();
		const int pad = width < 300 ? 11 : 16;
		const int middle = y + height / 2;
		font.drawInit(focused ? skin::White : (active ? skin::Ink : skin::MutedInk));
		font.drawString(x + pad, middle - font.getStringHeight(caption, fontSize) / 2, caption, fontSize, false);
		const char* value = buttonText && *buttonText ? *buttonText : "";
		const int room = width - 3 * pad - font.getStringWidth(caption, fontSize);
		const int measured = font.getStringWidth(value, fontSize);
		if (room > 0 && measured > 0)
		{
			const float scale = measured > room ? fontSize * room / measured : fontSize;
			font.drawInit(focused ? skin::White : (active ? skin::AccentInk : skin::MutedInk));
			font.drawString(x + width - pad - font.getStringWidth(value, scale),
			                middle - font.getStringHeight(value, scale) / 2, value, scale, false);
		}
	}
	else if (buttonText && *buttonText)
	{
		int strHeight;
		unsigned long CurrentTime;
		float scrollWidth, time_sec, scrollOffset;
		gfx.enableScissor(x + labelScissor, y, width - 2*labelScissor, height);
		GXColor ink = labelColor;
		if (focused) ink = skin::White;
		else if (!active) ink = skin::MutedInk;
		else if (selected) ink = skin::AccentInk;
		IplFont::getInstance().drawInit(ink);
		switch (labelMode)
		{
			case LABEL_CENTER:
			{
				const int textWidth = IplFont::getInstance().getStringWidth(*buttonText, fontSize);
				const float availableWidth = width - 2 * std::max(8, labelScissor);
				const float scale = textWidth > availableWidth ? fontSize * availableWidth / textWidth : fontSize;
				IplFont::getInstance().drawString((int)(x + width / 2), (int)(y + height / 2), *buttonText, scale, true);
				break;
			}
			case LABEL_LEFT:
				strHeight = IplFont::getInstance().getStringHeight(*buttonText, fontSize);
				IplFont::getInstance().drawString((int) (x+labelScissor), (int) (y+(height-strHeight)/2), *buttonText, fontSize, false);
				break;
			case LABEL_SCROLL:
				strHeight = IplFont::getInstance().getStringHeight(*buttonText, fontSize);
				scrollWidth = IplFont::getInstance().getStringWidth(*buttonText, fontSize)-width+2*labelScissor;
				scrollWidth = scrollWidth < 0.0f ? 0.0 : scrollWidth;
				CurrentTime = ticks_to_microsecs(gettick());
				time_sec = (float)(CurrentTime - StartTime)/1000000.0f;
				if (time_sec > SCROLL_PERIOD) StartTime = ticks_to_microsecs(gettick());
				scrollOffset = fabsf(fmodf(time_sec,SCROLL_PERIOD)-SCROLL_PERIOD/2)/(SCROLL_PERIOD/2);
				IplFont::getInstance().drawString((int) (x+labelScissor-(int)(scrollOffset*scrollWidth)), (int) (y+(height-strHeight)/2), *buttonText, fontSize, false);
				break;
			case LABEL_SCROLLONFOCUS:
				if(getFocus())
				{
					strHeight = IplFont::getInstance().getStringHeight(*buttonText, fontSize);
					scrollWidth = IplFont::getInstance().getStringWidth(*buttonText, fontSize)-width+2*labelScissor;
					scrollWidth = scrollWidth < 0.0f ? 0.0 : scrollWidth;
					CurrentTime = ticks_to_microsecs(gettick());
					time_sec = (float)(CurrentTime - StartTime)/1000000.0f;
					if (time_sec > SCROLL_PERIOD) StartTime = ticks_to_microsecs(gettick());
					scrollOffset = fabsf(fmodf(time_sec,SCROLL_PERIOD)-SCROLL_PERIOD/2)/(SCROLL_PERIOD/2);
					IplFont::getInstance().drawString((int) (x+labelScissor-(int)(scrollOffset*scrollWidth)), (int) (y+(height-strHeight)/2), *buttonText, fontSize, false);
				}
				else
				{
				strHeight = IplFont::getInstance().getStringHeight(*buttonText, fontSize);
				IplFont::getInstance().drawString((int) (x+labelScissor), (int) (y+(height-strHeight)/2), *buttonText, fontSize, false);
				}
				break;
		}
		gfx.disableScissor();
	}

}

void Button::updateTime(float deltaTime)
{
	//Overload in Component class
	//Add interpolator class & update here?
}

Component* Button::updateFocus(int direction, int buttonsPressed)
{
	Component* newFocus = NULL;
	if(!getFocus() && active)
	{
		setFocus(true);
		newFocus = this;
	}
	else if (!getFocus() && !active)
	{
		//try to move direction, and if new component found send to focus manager and remove focus for current component
		if (getNextFocus(direction))
			newFocus = (getNextFocus(direction))->updateFocus(direction, buttonsPressed);
		else
			newFocus = getNextFocus(direction);
	}
	else
	{
		if (getNextFocus(direction))
			newFocus = (getNextFocus(direction))->updateFocus(direction, buttonsPressed);
		if (newFocus)
			setFocus(false);
		else
			newFocus = this;
	}
	if (newFocus == this)
	{
		//finally update button behavior based on buttons pressed
		if(buttonsPressed & Focus::ACTION_BACK)
			doReturn();
		else if (buttonsPressed & Focus::ACTION_SELECT)
			doClicked();
	}
	return newFocus;
}

void Button::setLabelColor(GXColor color)
{
	labelColor = color;
}

} //namespace menu 

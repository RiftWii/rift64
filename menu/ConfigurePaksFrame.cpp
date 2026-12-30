/**
 * Wii64 - ConfigurePaksFrame.cpp
 * Copyright (C) 2009, 2010 sepp256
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

#include "MenuContext.h"
#include "ConfigurePaksFrame.h"
#include "SettingsFrame.h"
#include "MenuRow.h"
#include "../libgui/DropDown.h"
#include "../libgui/IPLFont.h"
#include "../libgui/MenuSkin.h"

extern "C" {
#include "../main/plugin.h"
#include "../main/rom.h"
#include "../gc_memory/pif.h"
}

#include "ControllerPorts.h"

extern MenuContext* pMenuContext;

namespace {
MenuRow paks[4];
const char* const types[] = { "Memory Pak", "Rumble Pak" };

void choosePak()
{
	for (int i = 0; i < 4; ++i)
	{
		if (!paks[i].button->getFocus()) continue;
		const int choice = menu::DropDown::getInstance().choose(types, 2, pakMode[i], ports::players[i]);
		if (choice < 0) return;
		pakMode[i] = choice;
		if (Controls[i].Present)
			Controls[i].Plugin = choice == PAKMODE_MEMPAK ? PLUGIN_MEMPAK : PLUGIN_RAW;
		return;
	}
}

void back()
{
	pMenuContext->setActiveFrame(MenuContext::FRAME_SETTINGS, SettingsFrame::SUBMENU_INPUT);
}
}

ConfigurePaksFrame::ConfigurePaksFrame()
{
	for (int i = 0; i < 4; ++i)
		paks[i].init(this, 64, 122 + i * 57, 512, 44, choosePak, back, 0.9f);
	for (int i = 0; i < 4; ++i)
		paks[i].link(paks[(i + 3) % 4].button, paks[(i + 1) % 4].button, nullptr, nullptr);
	setDefaultFocus(paks[0].button);
	setBackFunc(back);
	setEnabled(true);
}

ConfigurePaksFrame::~ConfigurePaksFrame()
{
	for (MenuRow& row : paks) row.destroy(this);
}

void ConfigurePaksFrame::activateSubmenu(int)
{
	setDefaultFocus(paks[0].button);
}

void ConfigurePaksFrame::drawChildren(menu::Graphics& gfx)
{
	if (!isVisible()) return;
	for (int i = 0; i < 4; ++i)
		paks[i].set(types[static_cast<int>(pakMode[i])], ports::players[i]);
	Frame::drawChildren(gfx);
	menu::IplFont& font = menu::IplFont::getInstance();
	font.drawInit(menu::skin::Ink);
	font.drawString(320, 94, "Choose an accessory for each player.", 0.87f, true);
	font.drawInit(menu::skin::MutedInk);
	font.drawString(320, 372, "Memory Pak stores progress in supported games.", 0.78f, true);
	font.drawString(320, 397, "Rumble Pak turns on vibration for compatible controllers.", 0.76f, true);
}

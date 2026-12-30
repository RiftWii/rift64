/**
 * Wii64 - ConfigureInputFrame.cpp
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
#include "SettingsFrame.h"
#include "ConfigureInputFrame.h"
#include "ControllerPorts.h"
#include "MenuRow.h"
#include "../libgui/DropDown.h"
#include "../libgui/IPLFont.h"
#include "../libgui/MenuSkin.h"

extern MenuContext* pMenuContext;

namespace {
MenuRow assignment[5];
const char* const modes[] = { "Manual", "Automatic" };
const char* const devices[] = {
	"None", "GameCube 1", "GameCube 2", "GameCube 3", "GameCube 4",
#ifdef HW_RVL
	"Wii 1", "Wii 2", "Wii 3", "Wii 4"
#endif
};

int deviceIndex(int player)
{
	if (padType[player] == PADTYPE_GAMECUBE) return 1 + padAssign[player];
	if (padType[player] == PADTYPE_WII) return 5 + padAssign[player];
	return 0;
}

void chooseAssignment()
{
	menu::DropDown& picker = menu::DropDown::getInstance();
	if (assignment[0].button->getFocus())
	{
		const int choice = picker.choose(modes, 2, padAutoAssign, "Controller Assignment");
		if (choice >= 0) padAutoAssign = choice;
		return;
	}
	for (int i = 0; i < 4; ++i)
	{
		if (!assignment[i + 1].button->getFocus()) continue;
		char title[64];
		snprintf(title, sizeof(title), "Assign %s manually", ports::players[i]);
		const int count = sizeof(devices) / sizeof(devices[0]);
		const int choice = picker.choose(devices, count, deviceIndex(i), title, 326);
		if (choice < 0) return;
		padAutoAssign = PADAUTOASSIGN_MANUAL;
		if (choice == 0)
			padType[i] = PADTYPE_NONE;
		else
		{
			padType[i] = choice > 4 ? PADTYPE_WII : PADTYPE_GAMECUBE;
			padAssign[i] = (choice - 1) % 4;
		}
		return;
	}
}

void back()
{
	pMenuContext->setActiveFrame(MenuContext::FRAME_SETTINGS, SettingsFrame::SUBMENU_INPUT);
}
}

ConfigureInputFrame::ConfigureInputFrame()
{
	for (int i = 0; i < 5; ++i)
		assignment[i].init(this, 64, 98 + i * 54 + (i ? 12 : 0), 512, 43, chooseAssignment, back, 0.87f);
	for (int i = 0; i < 5; ++i)
		assignment[i].link(assignment[(i + 4) % 5].button, assignment[(i + 1) % 5].button, nullptr, nullptr);
	setDefaultFocus(assignment[0].button);
	setBackFunc(back);
	setEnabled(true);
}

ConfigureInputFrame::~ConfigureInputFrame()
{
	for (MenuRow& row : assignment) row.destroy(this);
}

void ConfigureInputFrame::activateSubmenu(int)
{
	setDefaultFocus(assignment[0].button);
}

void ConfigureInputFrame::drawChildren(menu::Graphics& gfx)
{
	if (!isVisible()) return;
	assignment[0].set(modes[static_cast<int>(padAutoAssign)], "Assignment");
	for (int i = 0; i < 4; ++i)
	{
		const virtualControllers_t& pad = virtualControllers[i];
		char label[64];
		if (pad.control && pad.control->available[pad.number])
			snprintf(label, sizeof(label), "%s %d", ports::controllerName(pad.control->identifier), pad.number + 1);
		else if (deviceIndex(i))
			snprintf(label, sizeof(label), "%s  (offline)", devices[deviceIndex(i)]);
		else
			snprintf(label, sizeof(label), "None");
		assignment[i + 1].set(label, ports::players[i]);
	}
	Frame::drawChildren(gfx);
	menu::IplFont& font = menu::IplFont::getInstance();
	font.drawInit(menu::skin::MutedInk);
	font.drawString(320, 393, padAutoAssign ? "Choosing a player switches to manual assignment." :
	                "Wii ports include the Remote and its attached controller.", 0.76f, true);
}

/**
 * Wii64 - ConfigureButtonsFrame.cpp
 * Copyright (C) 2010 sepp256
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
#include "ConfigureButtonsFrame.h"
#include "ConfigFiles.h"
#include "ControllerPorts.h"
#include "MappingGrid.h"
#include "ProblemReport.h"
#include "MenuRow.h"
#include "../libgui/DropDown.h"
#include "../libgui/IPLFont.h"
#include "../libgui/MenuSkin.h"
#include "../libgui/MessageBox.h"
#include "../main/wii64config.h"

extern MenuContext* pMenuContext;

namespace {
using namespace mapping;

MenuRow rows[Count];
int player = 0;
int slot = 0;

struct Binding
{
	const char* label;
	button_t* controller_config_t::* field;
};

constexpr Binding bindings[] = {
	{"D-Up", &controller_config_t::DU}, {"C-Up", &controller_config_t::CU},
	{"D-Left", &controller_config_t::DL}, {"C-Left", &controller_config_t::CL},
	{"D-Down", &controller_config_t::DD}, {"C-Down", &controller_config_t::CD},
	{"D-Right", &controller_config_t::DR}, {"C-Right", &controller_config_t::CR},
	{"L", &controller_config_t::L}, {"R", &controller_config_t::R},
	{"Z (rear)", &controller_config_t::Z}, {"Start", &controller_config_t::START},
	{"B", &controller_config_t::B}, {"A", &controller_config_t::A},
	{"Stick", &controller_config_t::analog}, {"Axes", nullptr},
	{"Menu combo", &controller_config_t::exit}
};
static_assert(sizeof(bindings) / sizeof(bindings[0]) == Count - DUp);
const char* const axes[] = {"Normal", "Invert Y", "Invert X", "Invert X and Y"};
const char* const slots[] = {"Slot 1", "Slot 2", "Slot 3", "Slot 4"};

void back()
{
	pMenuContext->setActiveFrame(MenuContext::FRAME_SETTINGS, SettingsFrame::SUBMENU_INPUT);
}

void editBinding(int cell, controller_t& pad, controller_config_t& config)
{
	const Binding& binding = bindings[cell - DUp];
	menu::DropDown& picker = menu::DropDown::getInstance();
	if (cell == Axis)
	{
		const int choice = picker.choose(axes, 4, config.inverted, "Stick axes");
		if (choice >= 0) config.inverted = choice;
		return;
	}

	button_t* choices = pad.buttons;
	int count = pad.num_buttons;
	if (cell == Stick)
	{
		choices = pad.analog_sources;
		count = pad.num_analog_sources;
	}
	else if (cell == MenuCombo)
	{
		choices = pad.menu_combos;
		count = pad.num_menu_combos;
	}
	button_t*& current = config.*binding.field;
	const char* names[menu::DropDown::MAX_CHOICES];
	if (count > menu::DropDown::MAX_CHOICES) count = menu::DropDown::MAX_CHOICES;
	// Keep the physical D-pad in the same order as the N64 column.
	// Translate the selection back to its original configuration index.
	int order[menu::DropDown::MAX_CHOICES];
	for (int i = 0; i < count; ++i) order[i] = i;
	if (count >= 5 && !strcmp(choices[3].name, "D-Right") && !strcmp(choices[4].name, "D-Down"))
		std::swap(order[3], order[4]);
	int selected = 0;
	for (int i = 0; i < count; ++i)
	{
		names[i] = choices[order[i]].name;
		if (current == &choices[order[i]]) selected = i;
	}
	char title[48];
	snprintf(title, sizeof(title), "Choose a control for %s", binding.label);
	const int choice = picker.choose(names, count, selected, title, 348);
	if (choice >= 0)
	{
		current = &choices[order[choice]];
		report::log(report::Remapped, player + 1);
	}
}

void selectCell()
{
	int cell = 0;
	while (cell < Count && !rows[cell].button->getFocus()) ++cell;
	if (cell == Count) return;
	if (cell == NextPad)
	{
		player = (player + 1) % 4;
		return;
	}

	// The assignment can change while a picker is open. Only edit the pad
	// that supplied those choices, never a replacement controller.
	const virtualControllers_t pad = virtualControllers[player];
	if (!pad.control || !pad.config) return;
	menu::MessageBox& box = menu::MessageBox::getInstance();
	char message[160];
	switch (cell)
	{
	case Defaults:
		if (box.askMessage("Restore the default buttons for this player?\nYour saved slots will stay the same."))
			*pad.config = pad.control->config_default;
		break;
	case Slot:
	{
		const int choice = menu::DropDown::getInstance().choose(slots, 4, slot, "Choose a slot");
		if (choice >= 0) slot = choice;
		break;
	}
	case Load:
		*pad.config = pad.control->config_slot[slot];
		snprintf(message, sizeof(message), "Loaded slot %d.", slot + 1);
		box.fadeMessage(message);
		break;
	case Save:
	{
		snprintf(message, sizeof(message), "Save this layout to slot %d on %s?\nThis replaces the layout in that slot.",
		         slot + 1, config::onUsb() ? "USB" : "SD");
		if (!box.askMessage(message)) break;
		controller_config_t& saved = pad.control->config_slot[slot];
		const controller_config_t previous = saved;
		saved = *pad.config;
		if (!config::save(config::onUsb(), pad.control))
		{
			saved = previous;
			box.setMessage("Could not save the layout.\nCheck the drive and available space.");
			break;
		}
		snprintf(message, sizeof(message), "Saved slot %d on %s.\nTo load it at startup, choose it under\nInput > Startup Slot and save settings.",
		         slot + 1, config::onUsb() ? "USB" : "SD");
		box.setMessage(message);
		break;
	}
	default:
		editBinding(cell, *pad.control, *pad.config);
	}
}

menu::Button* neighbor(int index)
{
	return index < 0 ? nullptr : rows[index].button;
}

void linkCell(int cell)
{
	const Neighbors n = neighbors(cell);
	rows[cell].link(neighbor(n.up), neighbor(n.down), neighbor(n.left), neighbor(n.right));
}
} // namespace

ConfigureButtonsFrame::ConfigureButtonsFrame()
{
	const char* toolbar[] = {"Next Pad", "Defaults", "Slot 1", "Load", "Save"};
	for (int i = 0; i < DUp; ++i)
	{
		rows[i].init(this, 48 + 110 * i, 100, 104, 32, selectCell, back, 0.77f);
		rows[i].set(toolbar[i]);
	}
	for (int i = DUp; i < Count; ++i)
	{
		const int row = (i - DUp) / 2;
		const int column = (i - DUp) % 2;
		rows[i].init(this, 48 + column * 276, 140 + row * 31, i == MenuCombo ? 544 : 268,
		             27, selectCell, back, 0.76f);
	}
	for (int i = 0; i < Count; ++i) linkCell(i);
	setDefaultFocus(rows[NextPad].button);
	setBackFunc(back);
	setEnabled(true);
}

ConfigureButtonsFrame::~ConfigureButtonsFrame()
{
	for (MenuRow& row : rows) row.destroy(this);
}

void ConfigureButtonsFrame::activateSubmenu(int submenu)
{
	if (submenu >= 0 && submenu < SUBMENU_N64_PADNONE) player = submenu;
	setDefaultFocus(rows[NextPad].button);
}

void ConfigureButtonsFrame::drawChildren(menu::Graphics& gfx)
{
	if (!isVisible()) return;
	const virtualControllers_t& pad = virtualControllers[player];
	const bool assigned = pad.control && pad.config;
	for (int i = 1; i < Count; ++i) rows[i].show(assigned);
	menu::IplFont& font = menu::IplFont::getInstance();
	font.drawInit(menu::skin::Ink);
	char title[80];
	if (assigned)
	{
		linkCell(NextPad);
		if (rows[Stick].button->getFocus() || rows[Axis].button->getFocus())
			rows[MenuCombo].button->setNextFocus(menu::Focus::DIRECTION_UP,
			        rows[Axis].button->getFocus() ? rows[Axis].button : rows[Stick].button);
		snprintf(title, sizeof(title), "N64 Player %d    >    %s %d", player + 1,
		         ports::controllerName(pad.control->identifier), pad.number + 1);
		rows[Slot].set(slots[slot]);
		for (int i = DUp; i < Count; ++i)
		{
			const Binding& binding = bindings[i - DUp];
			const char* value = i == Axis ? axes[pad.config->inverted] : (pad.config->*binding.field)->name;
			rows[i].set(value, binding.label);
		}
	}
	else
	{
		rows[NextPad].link(nullptr, nullptr, nullptr, nullptr);
		if (menu::Focus::getInstance().getCurrentFrame() == this && !rows[NextPad].button->getFocus())
		{
			setDefaultFocus(rows[NextPad].button);
			menu::Focus::getInstance().clearPrimaryFocus();
		}
		snprintf(title, sizeof(title), "Player %d    /    No controller assigned", player + 1);
		font.drawString(320, 222, "Connect a controller or choose Next Pad.", 0.9f, true);
		font.drawString(320, 258, "Use Input > Assign Controllers to change players.", 0.76f, true);
	}
	font.drawString(320, 84, title, 0.82f, true);
	Frame::drawChildren(gfx);
}

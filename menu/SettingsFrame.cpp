/**
 * Wii64 - SettingsFrame.cpp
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

#include "../rift64_compat.h"
#include "MenuContext.h"
#include "SettingsFrame.h"
#include "MenuRow.h"
#include "ConfigFiles.h"
#include "ProblemReport.h"
#include "../libgui/DropDown.h"
#include "../libgui/IPLFont.h"
#include "../libgui/MenuSkin.h"
#include "../libgui/MessageBox.h"
#include "../main/wii64config.h"

extern MenuContext* pMenuContext;
extern GXRModeObj* rmode;
extern BOOL hasLoadedROM;
void gfx_set_window(int x, int y, int width, int height);
void Func_ResetROM();

namespace {
enum Action
{
	GameDevice, StateDevice, Cpu, Timing, SaveSettings, ProblemReport,
	FrameRate, Screen, CpuDrawing, Smoothing, ScreenTexture,
	Buttons, Controllers, Paks, StartupSlot, SaveLayouts,
	Audio, Speed, Pitch, Clock,
	LoadSaves, WriteSaves, SaveType
};

struct Setting
{
	Action action;
	const char* label;
	const char* hint;
};

const Setting general[] = {
	{GameDevice, "Game Saves", "Where the game reads and writes your progress."},
	{StateDevice, "Save States", "Where Rift64 keeps snapshots of a running game."},
	{Cpu, "CPU Emulator", "Recompiler is faster. Try Interpreter if a game will not start."},
	{Timing, "Game Timing", "Changes the N64 clock rate. Changing it restarts the game."},
	{SaveSettings, "Save Settings", "Keep these settings for next time on SD or USB."},
	{ProblemReport, "Send a Problem Report", "Review what will be shared before sending."}
};
const Setting video[] = {
	{FrameRate, "Show Frame Rate", "Show frame rate and emulation speed during play."},
	{Screen, "Screen Mode", "Choose the shape of the picture for your TV."},
	{CpuDrawing, "CPU Screen Drawing", "Try this if parts of the picture are missing."},
	{Smoothing, "Smooth Textures", "Smooth pixel edges. This can slow games down."},
	{ScreenTexture, "Screen as Texture", "Use the game screen for effects such as reflections."}
};
const Setting input[] = {
	{Buttons, "Configure Buttons", "Choose a controller button for each N64 control."},
	{Controllers, "Assign Controllers", "Choose which controller each player uses."},
	{Paks, "Controller Paks", "Choose a Memory Pak or Rumble Pak for each player."},
	{StartupSlot, "Startup Slot", "Save settings after choosing which layout loads at startup."},
	{SaveLayouts, "Save All Layouts", "Copy all controller slots to SD or USB."}
};
const Setting audio[] = {
	{Audio, "Game Audio", "Turn sound on or off."},
	{Speed, "Speed Limit", "Video keeps the game closest to its original speed."},
	{Pitch, "Match Game Pitch", "Off keeps the pitch steadier when the game slows down."},
	{Clock, "Real-time Clock", "Use the console clock to pace the game."}
};
const Setting saves[] = {
	{LoadSaves, "Load Saves Automatically", "Read game saves when a game opens."},
	{WriteSaves, "Save Automatically", "Write in-game progress when you return to the menu."},
	{SaveType, "Default Save Type", "Used when a game has no known save type."}
};

struct Tab
{
	const char* title;
	const Setting* settings;
	int count;
};

template<int N>
constexpr Tab page(const char* title, const Setting (&settings)[N])
{
	static_assert(N <= 6);
	return {title, settings, N};
}

constexpr Tab pages[] = {
	page("General", general), page("Video", video), page("Input", input),
	page("Audio", audio), page("Saves", saves)
};
constexpr int tabCount = sizeof(pages) / sizeof(pages[0]);
MenuRow tabs[tabCount];
MenuRow rows[6];
int activeTab = 0;

struct Options
{
	const char* names[5];
	int count;
	int current;
};

Options options(Action action)
{
	switch (action)
	{
	case GameDevice: return {{"SD", "USB", "Memory Card A", "Memory Card B"}, 4, nativeSaveDevice};
	case StateDevice: return {{"SD", "USB"}, 2, saveStateDevice};
	case Cpu: return {{"Recompiler", "Interpreter"}, 2, dynacore == DYNACORE_PURE_INTERP};
	case Timing: return {{"1", "2", "3"}, 3, int(count_per_op) - 1};
	case FrameRate: return {{"Off", "On"}, 2, showFPSonScreen};
	case Screen: return {{"4:3", "16:9", "4:3 on 16:9"}, 3, screenMode};
	case CpuDrawing: return {{"Off", "On"}, 2, renderCpuFramebuffer};
	case Smoothing: return {{"Off", "On"}, 2, glN64_use2xSaiTextures};
	case ScreenTexture: return {{"Off", "On"}, 2, glN64_useFrameBufferTextures};
	case StartupSlot: return {{"Slot 1", "Slot 2", "Slot 3", "Slot 4", "Default"}, 5, loadButtonSlot};
	case Audio: return {{"Off", "On"}, 2, audioEnabled};
	case Speed: return {{"Off", "Video", "Frames"}, 3, Timers.limitVIs};
	case Pitch: return {{"Off", "On"}, 2, scalePitch};
	case Clock: return {{"Off", "On"}, 2, realTimeClock};
	case LoadSaves: return {{"Off", "On"}, 2, autoLoadSave};
	case WriteSaves: return {{"Off", "On"}, 2, autoSave};
	case SaveType:
		return {{rift64_save_type_name(0), rift64_save_type_name(1), rift64_save_type_name(2),
		         rift64_save_type_name(3), rift64_save_type_name(4)}, 5, defaultSaveType};
	default: return {};
	}
}

void apply(Action action, int value)
{
	switch (action)
	{
	case GameDevice: nativeSaveDevice = value; break;
	case StateDevice: saveStateDevice = value; break;
	case Cpu: dynacore = value ? DYNACORE_PURE_INTERP : DYNACORE_DYNAREC; break;
	case Timing:
		if (hasLoadedROM && !menu::MessageBox::getInstance().askMessage(
		    "Restart the game with the new timing?\nUnsaved progress will be lost.")) break;
		count_per_op = value + 1;
		Func_ResetROM();
		break;
	case FrameRate: showFPSonScreen = value; break;
	case Screen:
		screenMode = value;
		if (screenMode == SCREENMODE_16x9_PILLARBOX)
			gfx_set_window(80, 0, 480, rmode->efbHeight);
		else
			gfx_set_window(0, 0, 640, rmode->efbHeight);
#ifdef HW_RVL
		VIDEO_SetAspectRatio(VI_DISPLAY_BOTH, screenMode ? VI_ASPECT_1_1 : VI_ASPECT_3_4);
#endif
		break;
	case CpuDrawing: renderCpuFramebuffer = value; break;
	case Smoothing: glN64_use2xSaiTextures = value; break;
	case ScreenTexture: glN64_useFrameBufferTextures = value; break;
	case StartupSlot: loadButtonSlot = value; break;
	case Audio: audioEnabled = value; break;
	case Speed: Timers.limitVIs = value; break;
	case Pitch: scalePitch = value; break;
	case Clock: realTimeClock = value; break;
	case LoadSaves: autoLoadSave = value; break;
	case WriteSaves: autoSave = value; break;
	case SaveType: defaultSaveType = value; break;
	default: break;
	}
}

void saveToDevice(const Setting& setting)
{
	const char* devices[] = {"SD card", "USB drive"};
	const int choice = menu::DropDown::getInstance().choose(devices, 2, config::onUsb(), setting.label);
	if (choice < 0) return;
	const bool usb = choice == 1;
	bool ok = true;
	if (setting.action == SaveSettings)
		ok = config::save(usb);
	else
	{
		for (controller_t* controller : controller_ts)
			if (!config::save(usb, controller)) ok = false;
	}
	menu::MessageBox& box = menu::MessageBox::getInstance();
	if (ok) box.fadeMessage(usb ? "Saved to USB." : "Saved to SD.");
	else box.setMessage("Could not save everything.\nCheck the drive and available space.");
}

void back()
{
	pMenuContext->setActiveFrame(MenuContext::FRAME_MAIN);
}

void selectTab()
{
	for (int i = 0; i < tabCount; ++i)
		if (tabs[i].button->getFocus())
		{
			pMenuContext->getFrame(MenuContext::FRAME_SETTINGS)->activateSubmenu(i);
			return;
		}
}

void selectRow()
{
	const Tab& tab = pages[activeTab];
	int index = 0;
	while (index < tab.count && !rows[index].button->getFocus()) ++index;
	if (index == tab.count) return;
	const Setting& setting = tab.settings[index];
	switch (setting.action)
	{
	case Controllers:
		pMenuContext->setActiveFrame(MenuContext::FRAME_CONFIGUREINPUT, ConfigureInputFrame::SUBMENU_REINIT);
		return;
	case Buttons:
		pMenuContext->setActiveFrame(MenuContext::FRAME_CONFIGUREBUTTONS, ConfigureButtonsFrame::SUBMENU_N64_PADNONE);
		return;
	case Paks:
		pMenuContext->setActiveFrame(MenuContext::FRAME_CONFIGUREPAKS, ConfigurePaksFrame::SUBMENU_REINIT);
		return;
	case SaveSettings:
	case SaveLayouts:
		saveToDevice(setting);
		return;
	case ProblemReport:
		showProblemReport();
		return;
	default:
		const Options list = options(setting.action);
		const int choice = menu::DropDown::getInstance().choose(list.names, list.count, list.current, setting.label);
		if (choice >= 0 && choice != list.current)
		{
			apply(setting.action, choice);
			if (options(setting.action).current == choice)
				report::log(report::SettingsChanged, activeTab);
		}
	}
}
} // namespace

SettingsFrame::SettingsFrame()
{
	for (int i = 0; i < tabCount; ++i)
	{
		tabs[i].init(this, 48 + i * 110, 80, 104, 36, selectTab, back, 0.84f);
		tabs[i].set(pages[i].title);
	}
	for (int i = 0; i < 6; ++i)
		rows[i].init(this, 48, 129 + i * 44, 544, 38, selectRow, back, 0.85f);
	setBackFunc(back);
	setEnabled(true);
	activateSubmenu(SUBMENU_GENERAL);
}

SettingsFrame::~SettingsFrame()
{
	for (MenuRow& tab : tabs) tab.destroy(this);
	for (MenuRow& row : rows) row.destroy(this);
}

void SettingsFrame::activateSubmenu(int submenu)
{
	if (submenu < 0 || submenu >= tabCount) return;
	// Back from an input screen lands on the row that opened it.
	const bool returning = submenu == SUBMENU_INPUT && activeTab == SUBMENU_INPUT;
	activeTab = submenu;
	const int count = pages[submenu].count;
	for (int i = 0; i < tabCount; ++i)
	{
		tabs[i].button->setSelected(i == submenu);
		tabs[i].link(rows[count - 1].button, rows[0].button,
		             tabs[(i + tabCount - 1) % tabCount].button, tabs[(i + 1) % tabCount].button);
	}
	for (int i = 0; i < 6; ++i)
	{
		rows[i].show(i < count);
		if (i < count)
			rows[i].link(i == 0 ? tabs[submenu].button : rows[i - 1].button,
			             i == count - 1 ? tabs[submenu].button : rows[i + 1].button, nullptr, nullptr);
	}
	if (!returning) setDefaultFocus(tabs[submenu].button);
}

void SettingsFrame::drawChildren(menu::Graphics& gfx)
{
	if (!isVisible()) return;
	const int step = pageButtons.step();
	menu::Focus& focus = menu::Focus::getInstance();
	if (focus.getCurrentFrame() == this)
	{
		if (step)
		{
			const int target = (activeTab + step + tabCount) % tabCount;
			activateSubmenu(target);
			setDefaultFocus(tabs[target].button);
			focus.clearPrimaryFocus();
		}
		else if (!menu::Cursor::getInstance().isPointing())
		{
			for (int i = 0; i < tabCount; ++i)
				if (i != activeTab && tabs[i].button->getFocus()) activateSubmenu(i);
		}
	}

	const Tab& tab = pages[activeTab];
	const char* hint = "Left / Right   Change tab       Down   Browse options";
	for (int i = 0; i < tab.count; ++i)
	{
		const Setting& setting = tab.settings[i];
		const Options list = options(setting.action);
		const char* value = list.count == 0 ? ">" : "Default";
		if (list.current >= 0 && list.current < list.count) value = list.names[list.current];
		rows[i].set(value, setting.label);
		if (rows[i].button->getFocus()) hint = setting.hint;
	}
	Frame::drawChildren(gfx);
	menu::IplFont& font = menu::IplFont::getInstance();
	font.drawInit(menu::skin::MutedInk);
	font.drawString(320, 408, hint, 0.74f, true);
}

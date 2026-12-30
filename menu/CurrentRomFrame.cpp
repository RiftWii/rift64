/**
 * Wii64 - CurrentRomFrame.cpp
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

#include "MenuContext.h"
#include "CurrentRomFrame.h"
#include "MenuRow.h"
#include "../libgui/IPLFont.h"
#include "../libgui/MenuSkin.h"
#include "../libgui/MessageBox.h"
#include "../libgui/DropDown.h"
#include "../libgui/FocusManager.h"
#include "../main/rift64_cheats.h"
#include "../main/wii64config.h"

extern "C" {
#include "../gc_memory/memory.h"
#include "../gc_memory/Saves.h"
#include "../gc_memory/pif.h"
#include "../gc_memory/flashram.h"
#include "../main/rom.h"
#include "../main/plugin.h"
#include "../main/savestates.h"
#include "../fileBrowser/fileBrowser.h"
#include "../fileBrowser/fileBrowser-libfat.h"
#include "../fileBrowser/fileBrowser-CARD.h"
}

void Func_ShowRomInfo();
void Func_ResetROM();
void Func_LoadSave();
void Func_SaveGame();
void Func_LoadState();
void Func_SaveState();
void ChooseStateSlot();
void Func_ReturnFromCurrentRomFrame();

static void ChooseGameTiming();
static void ChooseGameSaveType();
static char slotText[64];

static void ShowCheats()
{
	const char* labels[CHEAT_LIMIT];
	int count = cheats_list(labels);
	char message[160];
	int skipped = cheats_skipped();
	if (skipped) {
		snprintf(message, sizeof(message), "%d cheat%s left out.\nCheck the names and codes.",
		         skipped, skipped == 1 ? "" : "s");
		menu::MessageBox::getInstance().setMessage(message);
		// The next dialog must not save the warning's OK button as this frame's focus.
		menu::Focus::getInstance().clearPrimaryFocus();
	}
	if (!count) {
		snprintf(message, sizeof(message), "No usable cheats. Check cheats/\n%08X-%08X.txt\nor %.20s%s.txt",
		         ROM_HEADER.CRC1, ROM_HEADER.CRC2, ROM_SETTINGS.goodname, saveregionstr());
		menu::MessageBox::getInstance().setMessage(message);
		return;
	}
	const int pageSize = 8;
	int first = 0, selected = 0;
	while (cheats_list(labels)) {
		const char* items[pageSize + 2];
		int n = 0;
		for (; n < pageSize && first + n < count; ++n) items[n] = labels[first + n];
		int choices = n;
		char next[32];
		if (first + n < count) {
			snprintf(next, sizeof(next), "Next page (%d/%d)", first / pageSize + 2,
			         (count + pageSize - 1) / pageSize);
			items[choices++] = next;
		}
		if (first) items[choices++] = "Previous page";
		selected = menu::DropDown::getInstance().choose(items, choices, selected, "Cheats", 470);
		if (selected < 0) break;
		// The picker returns inside a button callback. Clear its last item
		// before opening it again or it becomes the parent frame's focus.
		menu::Focus::getInstance().clearPrimaryFocus();
		if (selected >= n) {
			first += selected == n && first + n < count ? pageSize : -pageSize;
			selected = 0;
		} else if (!cheats_toggle(first + selected)) {
			menu::MessageBox::getInstance().setMessage("Could not save cheat choices.");
			break;
		}
	}
}
namespace {
enum GameAction { Info, Cheats, LoadFile, SaveFile, Slot, LoadState, SaveState, Timing, SaveType, Restart, ActionCount };
MenuRow game[ActionCount];

void confirmRestart()
{
	if (menu::MessageBox::getInstance().askMessage("Restart this game?\nUnsaved progress will be lost.", "Restart"))
		Func_ResetROM();
}

void linkWideRows(int side)
{
	game[Slot].link(game[LoadFile + side].button, game[LoadState + side].button, nullptr, nullptr);
	game[Timing].link(game[LoadState + side].button, game[SaveType].button, nullptr, nullptr);
	game[SaveType].link(game[Timing].button, game[Restart].button, nullptr, nullptr);
	game[Restart].link(game[SaveType].button, game[Info + side].button, nullptr, nullptr);
}
}

CurrentRomFrame::CurrentRomFrame()
{
	const ButtonFunc actions[] = { Func_ShowRomInfo, ShowCheats, Func_LoadSave, Func_SaveGame,
	                               ChooseStateSlot, Func_LoadState, Func_SaveState, ChooseGameTiming,
	                               ChooseGameSaveType, confirmRestart };
	const char* labels[] = { "Game Info", "Cheats", "Load Save File", "Save Game", "",
	                         "Load State", "Save State", "", "", "Restart Game" };
	const int lines[] = { 0, 0, 1, 1, 2, 3, 3, 4, 5, 6 };
	for (int i = 0; i < ActionCount; ++i)
	{
		const bool right = i == Cheats || i == SaveFile || i == SaveState;
		const bool wide = i == Slot || i >= Timing;
		game[i].init(this, right ? 326 : 48, 108 + 45 * lines[i], wide ? 544 : 266, 37,
		             actions[i], Func_ReturnFromCurrentRomFrame, 0.86f);
		game[i].set(labels[i]);
	}
	for (int side = 0; side < 2; ++side)
	{
		const int other = 1 - side;
		game[Info + side].link(game[Restart].button, game[LoadFile + side].button,
		                       game[Info + other].button, game[Info + other].button);
		game[LoadFile + side].link(game[Info + side].button, game[Slot].button,
		                           game[LoadFile + other].button, game[LoadFile + other].button);
		game[LoadState + side].link(game[Slot].button, game[Timing].button,
		                            game[LoadState + other].button, game[LoadState + other].button);
	}
	linkWideRows(0);
	setDefaultFocus(game[Info].button);
	setBackFunc(Func_ReturnFromCurrentRomFrame);
	setEnabled(true);
}

CurrentRomFrame::~CurrentRomFrame()
{
	for (MenuRow& row : game) row.destroy(this);
}

void CurrentRomFrame::drawChildren(menu::Graphics& gfx)
{
	if (!isVisible()) return;
	// Remember the column across a full-width row, e.g. Save Game to Save State.
	for (int side = 0; side < 2; ++side)
	{
		if (game[Info + side].button->getFocus() || game[LoadFile + side].button->getFocus() ||
		    game[LoadState + side].button->getFocus())
			linkWideRows(side);
	}
	Frame::drawChildren(gfx);
	menu::IplFont& font = menu::IplFont::getInstance();
	const int width = font.getStringWidth(ROM_SETTINGS.goodname, 0.91f);
	font.drawInit(menu::skin::Ink);
	font.drawString(320, 87, ROM_SETTINGS.goodname, width > 536 ? 0.91f * 536 / width : 0.91f, true);
}

extern MenuContext *pMenuContext;
extern int rom_length;

void Func_ShowRomInfo()
{
	char country[50];
	countrycodestring(ROM_HEADER.Country_code & 0xFF, country);
	char info[256];
	snprintf(info, sizeof(info), "%.48s\n%s   /   %d MB\nGame ID   %08X-%08X",
	         ROM_SETTINGS.goodname, country, rom_length / 1024 / 1024, ROM_HEADER.CRC1, ROM_HEADER.CRC2);
	menu::MessageBox::getInstance().setMessage(info);
}

extern BOOL hasLoadedROM;
extern BOOL sramWritten;
extern BOOL eepromWritten;
extern BOOL mempakWritten;
extern BOOL flashramWritten;

#ifdef RIFT64
void CurrentRomFrame::refreshGameSettings()
{
	savestates_description(slotText, sizeof(slotText));
	game[Slot].set(slotText, "Save States");
	char timingValue[40];
	char saveTypeValue[64];
	const Rift64GameProfile effective = rom_resolve_game_settings(rom_profile);
	if (rom_profile.countPerOp)
		snprintf(timingValue, sizeof(timingValue), "%u", (unsigned)rom_profile.countPerOp);
	else
		snprintf(timingValue, sizeof(timingValue), "Automatic (%u)", (unsigned)effective.countPerOp);

	const char* type = rift64_save_type_name(effective.saveType);
	if (rom_profile.saveType || !effective.saveType)
		snprintf(saveTypeValue, sizeof(saveTypeValue), "%s", type);
	else
		snprintf(saveTypeValue, sizeof(saveTypeValue), "Automatic (%s)", type);
	game[Timing].set(timingValue, "Game Timing");
	game[SaveType].set(saveTypeValue, "Game Save Type");
}

static bool SaveGameProfile(Rift64GameProfile next)
{
	if (!rift64_profile_save(ROM_HEADER.CRC1, ROM_HEADER.CRC2, next))
	{
		menu::MessageBox::getInstance().setMessage("Could not save this game's settings");
		return false;
	}
	rom_profile = next;
	CurrentRomFrame* frame = static_cast<CurrentRomFrame*>(pMenuContext->getFrame(MenuContext::FRAME_CURRENTROM));
	frame->refreshGameSettings();
	return true;
}

static void ChooseGameTiming()
{
	Rift64GameProfile next = rom_profile;
	const char* values[] = { "Automatic", "1", "2", "3", "4" };
	const int choice = menu::DropDown::getInstance().choose(values, 5, next.countPerOp, "Game Timing");
	if (choice < 0 || choice == next.countPerOp) return;
	next.countPerOp = choice;
	if (SaveGameProfile(next))
		menu::MessageBox::getInstance().fadeMessage("Saved. Restart the game to apply.");
}

static void ChooseGameSaveType()
{
	Rift64GameProfile next = rom_profile;
	const int count = RIFT64_SAVE_FLASHRAM + 1;
	const char* types[count];
	for (int i = 0; i < count; ++i) types[i] = rift64_save_type_name(i);
	const int choice = menu::DropDown::getInstance().choose(types, count, next.saveType, "Game Save Type");
	if (choice < 0 || choice == next.saveType) return;
	next.saveType = choice;
	const unsigned int previous = rom_resolve_game_settings(rom_profile).saveType;
	const unsigned int selected = rom_resolve_game_settings(next).saveType;
	if (!SaveGameProfile(next))
		return;

	if (selected != previous)
		menu::MessageBox::getInstance().setMessage(
			"Your old save stays in the saves folder beside the new one.\nRestart the game to apply.");
	else
		menu::MessageBox::getInstance().fadeMessage("Saved. Restart the game to apply.");
}

static bool SelectNativeSaveDevice()
{
	switch (nativeSaveDevice)
	{
		case NATIVESAVEDEVICE_SD:
		case NATIVESAVEDEVICE_FAT:
			saveFile_dir = nativeSaveDevice == NATIVESAVEDEVICE_SD ? &saveDir_libfat_Default : &saveDir_libfat;
			saveFile_init = fileBrowser_libfat_init;
			saveFile_deinit = fileBrowser_libfat_deinit;
			saveFile_readFile = fileBrowser_libfat_readFile;
			saveFile_writeFile = fileBrowser_libfat_writeFile;
			break;
		case NATIVESAVEDEVICE_CARDA:
		case NATIVESAVEDEVICE_CARDB:
			saveFile_dir = nativeSaveDevice == NATIVESAVEDEVICE_CARDA ? &saveDir_CARD_SlotA : &saveDir_CARD_SlotB;
			saveFile_init = fileBrowser_CARD_init;
			saveFile_deinit = fileBrowser_CARD_deinit;
			saveFile_readFile = fileBrowser_CARD_readFile;
			saveFile_writeFile = fileBrowser_CARD_writeFile;
			break;
		default:
			return false;
	}
	const int result = saveFile_init(saveFile_dir);
	if (nativeSaveDevice == NATIVESAVEDEVICE_CARDA || nativeSaveDevice == NATIVESAVEDEVICE_CARDB)
		return result == 0;
	return result != 0;
}

bool SaveBeforeSwitch()
{
	if (!eepromWritten && !sramWritten && !flashramWritten && !mempakWritten)
		return true;
	menu::MessageBox& box = menu::MessageBox::getInstance();
	bool save = box.askMessage("Save your progress and open the other game?");
	bool saved = false;
	if (save && SelectNativeSaveDevice()) {
		saved = (!eepromWritten || saveEeprom(saveFile_dir) == 1) &&
		        (!sramWritten || saveSram(saveFile_dir) == 1) &&
		        (!flashramWritten || saveFlashram(saveFile_dir) == 1) &&
		        (!mempakWritten || saveMempak(saveFile_dir) == 1);
		saveFile_deinit(saveFile_dir);
	}
	if (saved) return true;
	// Keep the first dialog's buttons out of the browser's focus history.
	menu::Focus::getInstance().clearPrimaryFocus();
	// Cancel is the default on both questions.
	return box.askMessage(save ?
		"Could not save. Open the other game anyway?\nProgress since the last save will be lost." :
		"Open the other game without saving?\nProgress since the last save will be lost.");
}

static bool SaveBeforeChangingType()
{
	if (!eepromWritten && !sramWritten && !flashramWritten)
		return true;
	if (!SelectNativeSaveDevice())
		return false;

	const bool saved = (!eepromWritten || saveEeprom(saveFile_dir) == 1) &&
	                   (!sramWritten || saveSram(saveFile_dir) == 1) &&
	                   (!flashramWritten || saveFlashram(saveFile_dir) == 1);
	saveFile_deinit(saveFile_dir);
	if (saved)
		eepromWritten = sramWritten = flashramWritten = false;
	return saved;
}
#endif

extern "C" {
void cpu_init();
void cpu_deinit();
}

void Func_SetPlayGame();

void Func_ResetROM()
{
	if(hasLoadedROM)
	{
#ifdef RIFT64
		const bool saveTypeChanged = ROM_SETTINGS.saveType != rom_resolve_game_settings(rom_profile).saveType;
		if (saveTypeChanged && !SaveBeforeChangingType())
		{
			menu::MessageBox::getInstance().setMessage("Could not save the old game data. Restart cancelled.");
			return;
		}
#endif
		cpu_deinit();
		romClosed_RSP();
		romClosed_input();
		romClosed_audio();
		romClosed_gfx();
		free_memory();
		
		rom_apply_game_settings();
		init_memory();
#ifdef RIFT64
		if (saveTypeChanged)
		{
			init_eeprom();
			reset_sram();
			reset_flashram();
			if (autoLoadSave)
			{
				bool mounted = SelectNativeSaveDevice();
				int result = loadNativeSaves(mounted ? saveFile_dir : NULL, 0, 0);
				if (result < 0)
					menu::MessageBox::getInstance().setMessage(nativeSaveWarning(result, 0));
				if (mounted) saveFile_deinit(saveFile_dir);
			}
			eepromWritten = sramWritten = flashramWritten = false;
		}
#endif
		romOpen_gfx();
		romOpen_audio();
		romOpen_input();
		cpu_init();
		menu::MessageBox::getInstance().setMessage("Game restarted");
		Func_SetPlayGame();
	}
}

void Func_LoadSave()
{
	if(!hasLoadedROM)
	{
		menu::MessageBox::getInstance().setMessage("Please load a ROM first");
		return;
	}

	bool mounted = SelectNativeSaveDevice();
	int result = loadNativeSaves(mounted ? saveFile_dir : NULL, 1, 1);
	if (mounted) saveFile_deinit(saveFile_dir);
	menu::MessageBox::getInstance().setMessage(result < 0 ? nativeSaveWarning(result, 1) :
	                                          result ? "Save loaded" : "No save found");
}

void Func_SaveGame()
{
  if(!flashramWritten && !sramWritten && !eepromWritten && !mempakWritten) {
    menu::MessageBox::getInstance().setMessage("Nothing to save");
    return;
  }
	switch (nativeSaveDevice)
  {
  	case NATIVESAVEDEVICE_SD:
  	case NATIVESAVEDEVICE_FAT:
  		// Adjust saveFile pointers
  		saveFile_dir = (nativeSaveDevice==NATIVESAVEDEVICE_SD) ? &saveDir_libfat_Default:&saveDir_libfat;
  		saveFile_readFile  = fileBrowser_libfat_readFile;
  		saveFile_writeFile = fileBrowser_libfat_writeFile;
  		saveFile_init      = fileBrowser_libfat_init;
  		saveFile_deinit    = fileBrowser_libfat_deinit;
  		break;
  	case NATIVESAVEDEVICE_CARDA:
  	case NATIVESAVEDEVICE_CARDB:
  		// Adjust saveFile pointers
  		saveFile_dir       = (nativeSaveDevice==NATIVESAVEDEVICE_CARDA) ? &saveDir_CARD_SlotA:&saveDir_CARD_SlotB;
  		saveFile_readFile  = fileBrowser_CARD_readFile;
  		saveFile_writeFile = fileBrowser_CARD_writeFile;
  		saveFile_init      = fileBrowser_CARD_init;
  		saveFile_deinit    = fileBrowser_CARD_deinit;
  		break;
  }

	// Try saving everything
	int amountSaves = flashramWritten + sramWritten + eepromWritten + mempakWritten;
	int result = 0;
	saveFile_init(saveFile_dir);
	result += saveEeprom(saveFile_dir);
	result += saveSram(saveFile_dir);
	result += saveMempak(saveFile_dir);
	result += saveFlashram(saveFile_dir);
	saveFile_deinit(saveFile_dir);

	if (result==amountSaves) {	
		switch (nativeSaveDevice)
		{
			case NATIVESAVEDEVICE_SD:
				menu::MessageBox::getInstance().setMessage("Saved game to SD card");
				break;
			case NATIVESAVEDEVICE_FAT:
				menu::MessageBox::getInstance().setMessage("Saved game to USB drive");
				break;
			case NATIVESAVEDEVICE_CARDA:
				menu::MessageBox::getInstance().setMessage("Saved game to Memory Card A");
				break;
			case NATIVESAVEDEVICE_CARDB:
				menu::MessageBox::getInstance().setMessage("Saved game to Memory Card B");
				break;
		}
		sramWritten = eepromWritten = mempakWritten = flashramWritten = false;
	}
	else		menu::MessageBox::getInstance().setMessage("Could not save the game.");
}

void Func_LoadState()
{
  if(!savestates_exists(LOADSTATE)) {
    menu::MessageBox::getInstance().setMessage("Save state missing or damaged");
  }
  else {
    savestates_job = LOADSTATE;
    menu::MessageBox::getInstance().setMessage("Resume the game to load this state.");
  }
}

void Func_SaveState()
{
  if(!savestates_exists(SAVESTATE)) {
    menu::MessageBox::getInstance().setMessage("Failed to create save state");
  }
  else {
    savestates_job = SAVESTATE;
	  menu::MessageBox::getInstance().setMessage("Resume the game to save this state.");
  }
}

void ChooseStateSlot()
{
	static unsigned int selected = 0;
	char descriptions[10][64];
	const char* options[10];
	for (int i = 0; i < 10; ++i)
	{
		savestates_select_slot(i);
		savestates_description(descriptions[i], sizeof(descriptions[i]));
		options[i] = descriptions[i];
	}
	// Queued saves have their own path. Restore the old slot before entering the picker.
	savestates_select_slot(selected);
	const int choice = menu::DropDown::getInstance().choose(options, 10, selected, "Save State Slot", 376);
	if (choice < 0) return;
	selected = choice;
	savestates_select_slot(selected);
	game[Slot].set(options[selected], "Save States");
}

void Func_ReturnFromCurrentRomFrame()
{
	pMenuContext->setActiveFrame(MenuContext::FRAME_MAIN);
}

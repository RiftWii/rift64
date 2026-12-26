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
#include "../libgui/Button.h"
#include "../libgui/TextBox.h"
#include "../libgui/FocusManager.h"
#include "../libgui/CursorManager.h"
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
void Func_StateCycle();
void Func_ReturnFromCurrentRomFrame();

#ifdef RIFT64
static void CycleGameTiming();
static void CycleGameSaveType();
static char timingValue[40];
static char saveTypeValue[64];
static char sectionLabel[] = "This game's settings";
static char timingLabel[] = "Game timing";
static char saveTypeLabel[] = "Game save type";
static char slotText[64];
static char* settingsLabels[] = {sectionLabel, timingLabel, saveTypeLabel, slotText};
static char cheatsLabel[] = "Cheats";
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
		selected = menu::DropDown::getInstance().choose(items, choices, selected, 175, 363, 410, 44);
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
#define NUM_FRAME_BUTTONS 10
#else
#define NUM_FRAME_BUTTONS 7
#endif
#define FRAME_BUTTONS currentRomFrameButtons
#define FRAME_STRINGS currentRomFrameStrings

static char FRAME_STRINGS[7][25] =
	{ "Show Game Info",
	  "Restart Game",
	  "Load Save File",
	  "Save Game",
	  "Load State",
	  "Save State",
	  "Slot 0"};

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
{ //	button	buttonStyle	buttonString		x		y		width	height	Up	Dwn	Lft	Rt	clickFunc			returnFunc
#ifdef RIFT64
	{	NULL,	BTN_A_NRM,	FRAME_STRINGS[0],	48,	 88,	252,	44,	5,	1,	-1,	7,	Func_ShowRomInfo,	Func_ReturnFromCurrentRomFrame },
	{	NULL,	BTN_A_NRM,	FRAME_STRINGS[2],	48,	143,	252,	44,	0,	2,	-1,	7,	Func_LoadSave,		Func_ReturnFromCurrentRomFrame },
	{	NULL,	BTN_A_NRM,	FRAME_STRINGS[3],	48,	198,	252,	44,	1,	3,	-1,	8,	Func_SaveGame,		Func_ReturnFromCurrentRomFrame },
	{	NULL,	BTN_A_NRM,	FRAME_STRINGS[4],	48,	253,	160,	44,	2,	4,	-1,	6,	Func_LoadState,		Func_ReturnFromCurrentRomFrame },
	{	NULL,	BTN_A_NRM,	FRAME_STRINGS[5],	48,	308,	160,	44,	3,	5,	-1,	6,	Func_SaveState,		Func_ReturnFromCurrentRomFrame },
	{	NULL,	BTN_A_NRM,	FRAME_STRINGS[1],	48,	363,	252,	44,	4,	0,	-1,	8,	Func_ResetROM,		Func_ReturnFromCurrentRomFrame },
	{	NULL,	BTN_A_NRM,	FRAME_STRINGS[6],	218,	280,	82,	44,	3,	4,	3,	8,	Func_StateCycle,	Func_ReturnFromCurrentRomFrame },
	{	NULL,	BTN_A_NRM,	timingValue,		324,	164,	268,	44,	9,	8,	1,	-1,	CycleGameTiming,	Func_ReturnFromCurrentRomFrame },
	{	NULL,	BTN_A_NRM,	saveTypeValue,		324,	273,	268,	44,	7,	9,	6,	-1,	CycleGameSaveType,	Func_ReturnFromCurrentRomFrame },
	{	NULL,	BTN_A_NRM,	cheatsLabel,		324,	363,	268,	44,	8,	7,	5,	-1,	ShowCheats,	Func_ReturnFromCurrentRomFrame },
#else
	{	NULL,	BTN_A_NRM,	FRAME_STRINGS[0],	132.0,	 82.0,	376.0,	 46.0,	 5,	 1,	-1,	-1,	Func_ShowRomInfo,	Func_ReturnFromCurrentRomFrame }, // Show ROM Info
	{	NULL,	BTN_A_NRM,	FRAME_STRINGS[2],	132.0,	137.0,	376.0,	 46.0,	 0,	 2,	-1,	-1,	Func_LoadSave,		Func_ReturnFromCurrentRomFrame }, // Load Native Save
	{	NULL,	BTN_A_NRM,	FRAME_STRINGS[3],	132.0,	192.0,	376.0,	 46.0,	 1,	 3,	-1,	-1,	Func_SaveGame,		Func_ReturnFromCurrentRomFrame }, // Save Native Save
	{	NULL,	BTN_A_NRM,	FRAME_STRINGS[4],	132.0,	247.0,	244.0,	 46.0,	 2,	 4,	-1,	 6,	Func_LoadState,		Func_ReturnFromCurrentRomFrame }, // Load State
	{	NULL,	BTN_A_NRM,	FRAME_STRINGS[5],	132.0,	302.0,	244.0,	 46.0,	 3,	 5,	-1,	 6,	Func_SaveState,		Func_ReturnFromCurrentRomFrame }, // Save State
	{	NULL,	BTN_A_NRM,	FRAME_STRINGS[1],	132.0,	357.0,	376.0,	 46.0,	 4,	 0,	-1,	-1,	Func_ResetROM,		Func_ReturnFromCurrentRomFrame }, // Restart Game
	{	NULL,	BTN_A_NRM,	FRAME_STRINGS[6],	388.0,	274.0,	120.0,	 46.0,	 3,	 4,	 3,	-1,	Func_StateCycle,	Func_ReturnFromCurrentRomFrame }, // Cycle State
#endif
};

CurrentRomFrame::CurrentRomFrame()
{
	for (int i = 0; i < NUM_FRAME_BUTTONS; i++)
		FRAME_BUTTONS[i].button = new menu::Button(FRAME_BUTTONS[i].buttonStyle, &FRAME_BUTTONS[i].buttonString, 
										FRAME_BUTTONS[i].x, FRAME_BUTTONS[i].y, 
										FRAME_BUTTONS[i].width, FRAME_BUTTONS[i].height);

	for (int i = 0; i < NUM_FRAME_BUTTONS; i++)
	{
		if (FRAME_BUTTONS[i].focusUp != -1) FRAME_BUTTONS[i].button->setNextFocus(menu::Focus::DIRECTION_UP, FRAME_BUTTONS[FRAME_BUTTONS[i].focusUp].button);
		if (FRAME_BUTTONS[i].focusDown != -1) FRAME_BUTTONS[i].button->setNextFocus(menu::Focus::DIRECTION_DOWN, FRAME_BUTTONS[FRAME_BUTTONS[i].focusDown].button);
		if (FRAME_BUTTONS[i].focusLeft != -1) FRAME_BUTTONS[i].button->setNextFocus(menu::Focus::DIRECTION_LEFT, FRAME_BUTTONS[FRAME_BUTTONS[i].focusLeft].button);
		if (FRAME_BUTTONS[i].focusRight != -1) FRAME_BUTTONS[i].button->setNextFocus(menu::Focus::DIRECTION_RIGHT, FRAME_BUTTONS[FRAME_BUTTONS[i].focusRight].button);
		FRAME_BUTTONS[i].button->setActive(true);
		if (FRAME_BUTTONS[i].clickedFunc) FRAME_BUTTONS[i].button->setClicked(FRAME_BUTTONS[i].clickedFunc);
		if (FRAME_BUTTONS[i].returnFunc) FRAME_BUTTONS[i].button->setReturn(FRAME_BUTTONS[i].returnFunc);
		add(FRAME_BUTTONS[i].button);
		menu::Cursor::getInstance().addComponent(this, FRAME_BUTTONS[i].button, FRAME_BUTTONS[i].x, 
												FRAME_BUTTONS[i].x+FRAME_BUTTONS[i].width, FRAME_BUTTONS[i].y, 
												FRAME_BUTTONS[i].y+FRAME_BUTTONS[i].height);
	}
#ifdef RIFT64
	const float labelY[] = {99, 142, 251, 342};
	for (int i = 0; i < 4; ++i)
	{
		gameSettingsText[i] = new menu::TextBox(&settingsLabels[i], 458, labelY[i],
		                                         i == 0 ? 1.0f : 0.86f, true);
		add(gameSettingsText[i]);
	}
#endif
	setDefaultFocus(FRAME_BUTTONS[0].button);
	setBackFunc(Func_ReturnFromCurrentRomFrame);
	setEnabled(true);

}

CurrentRomFrame::~CurrentRomFrame()
{
#ifdef RIFT64
	for (int i = 0; i < 4; ++i)
		delete gameSettingsText[i];
#endif
	for (int i = 0; i < NUM_FRAME_BUTTONS; i++)
	{
		menu::Cursor::getInstance().removeComponent(this, FRAME_BUTTONS[i].button);
		delete FRAME_BUTTONS[i].button;
	}

}

extern MenuContext *pMenuContext;
extern int rom_length;

void Func_ShowRomInfo()
{
	char RomInfo[256] = "";
	char buffer [50];
	char buffer2 [50];
	sprintf(buffer,"Rom name: %s\n",ROM_SETTINGS.goodname);
	strcat(RomInfo,buffer);
	sprintf(buffer,"Rom size: %d Mb\n",rom_length/1024/1024);
	strcat(RomInfo,buffer);
	if(ROM_HEADER.Manufacturer_ID == 'N') sprintf(buffer,"Manufacturer: Nintendo\n");
	else sprintf(buffer,"Manufacturer: %x\n", ROM_HEADER.Manufacturer_ID);
	strcat(RomInfo,buffer);
	countrycodestring(ROM_HEADER.Country_code&0xFF, buffer2);
	sprintf(buffer,"Country: %s\n",buffer2);
	strcat(RomInfo,buffer);

	menu::MessageBox::getInstance().setMessage(RomInfo);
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

static void CycleGameTiming()
{
	Rift64GameProfile next = rom_profile;
	next.countPerOp = (next.countPerOp + 1) % 5;
	if (SaveGameProfile(next))
		menu::MessageBox::getInstance().fadeMessage("Saved. Restart the game to apply.");
}

static void CycleGameSaveType()
{
	Rift64GameProfile next = rom_profile;
	next.saveType = (next.saveType + 1) % (RIFT64_SAVE_FLASHRAM + 1);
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
				menu::MessageBox::getInstance().setMessage("Saved game to FAT device");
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
	else		menu::MessageBox::getInstance().setMessage("Failed to Save");
}

void Func_LoadState()
{
  if(!savestates_exists(LOADSTATE)) {
    menu::MessageBox::getInstance().setMessage("Save state missing or damaged");
  }
  else {
    savestates_job = LOADSTATE;
    menu::MessageBox::getInstance().setMessage("Gameplay will resume from the savestate");
  }
}

void Func_SaveState()
{
  if(!savestates_exists(SAVESTATE)) {
    menu::MessageBox::getInstance().setMessage("Failed to create save state");
  }
  else {
    savestates_job = SAVESTATE;
	  menu::MessageBox::getInstance().setMessage("Gameplay will be saved once resumed");
  }
}

static unsigned int which_slot = 0;

void Func_StateCycle()
{
	which_slot = (which_slot+1) %10;
	savestates_select_slot(which_slot);
	savestates_description(slotText, sizeof(slotText));
	FRAME_STRINGS[6][5] = which_slot + '0';
}

void Func_ReturnFromCurrentRomFrame()
{
	pMenuContext->setActiveFrame(MenuContext::FRAME_MAIN);
}

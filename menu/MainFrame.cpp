/**
 * Wii64 - MainFrame.cpp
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
#include "MainFrame.h"
#include "ProblemReport.h"
#include "SettingsFrame.h"
#include "../libgui/Button.h"
#include "../libgui/Gui.h"
#include "../libgui/InputStatusBar.h"
#include "../libgui/InputManager.h"
#include "../libgui/FocusManager.h"
#include "../libgui/CursorManager.h"
#include "../libgui/MessageBox.h"
#include "../main/wii64config.h"
#include "../main/rift64_profile.h"
#include "../main/rift64_version.h"
#include "../riftwii/rift64_return.h"
#ifdef DEBUGON
# include <debug.h>
#endif
extern "C" {
#ifdef WII
#include <di/di.h>
#endif 
#include "../gc_memory/memory.h"
#include "../gc_memory/Saves.h"
#include "../main/plugin.h"
#include "../main/guifuncs.h"
#include "../main/savestates.h"
#include "../fileBrowser/fileBrowser.h"
#include "../fileBrowser/fileBrowser-libfat.h"
#include "../fileBrowser/fileBrowser-CARD.h"
#include "../fileBrowser/fileBrowser-SMB.h"
#include "../main/gc_dvd.h"
#ifdef RIFT64
#include "../main/ROM-Cache.h"
#endif
}
#include <ogc/dvd.h>

void Func_LoadROM();
void Func_CurrentROM();
void Func_Settings();
void Func_Credits();
void Func_ExitToLoader();
void Func_ReturnToRiftWii();
void Func_PlayGame();

#define NUM_MAIN_BUTTONS 7
#define FRAME_BUTTONS mainFrameButtons
#define FRAME_STRINGS mainFrameStrings

char FRAME_STRINGS[8][20] =
	{ "Load ROM",
	  "Current ROM",
	  "Settings",
	  "Credits",
	  "Exit to Loader",
	  "Play Game",
	  "Resume Game",
	  "Return to RiftWii"};


namespace {
enum MainButton
{
	LOAD_ROM, CURRENT_ROM, SETTINGS, CREDITS, QUIT, PLAY_GAME, RETURN_TO_RIFTWII
};

struct ButtonInfo
{
	menu::Button* button;
	char* label;
	ButtonFunc clickedFunc;
} FRAME_BUTTONS[NUM_MAIN_BUTTONS] =
{
	{ NULL, FRAME_STRINGS[0], Func_LoadROM },
	{ NULL, FRAME_STRINGS[1], Func_CurrentROM },
	{ NULL, FRAME_STRINGS[2], Func_Settings },
	{ NULL, FRAME_STRINGS[3], Func_Credits },
	{ NULL, FRAME_STRINGS[4], Func_ExitToLoader },
	{ NULL, FRAME_STRINGS[5], Func_PlayGame },
	{ NULL, FRAME_STRINGS[7], Func_ReturnToRiftWii },
};

const float buttonX = 304.0f;
const float firstRowY = 85.0f;
const float buttonWidth = 288.0f;
const float buttonHeight = 40.0f;
}

extern BOOL hasLoadedROM;

MainFrame::MainFrame()
{
	inputStatusBar = new menu::InputStatusBar(48, 230);
	add(inputStatusBar);

	for (int i = 0; i < NUM_MAIN_BUTTONS; i++)
	{
		ButtonInfo& item = FRAME_BUTTONS[i];
		item.button = new menu::Button(BTN_A_NRM, &item.label,
		                               buttonX, firstRowY, buttonWidth, buttonHeight);
		item.button->setActive(true);
		item.button->setClicked(item.clickedFunc);
		add(item.button);
	}
	setEnabled(true);
}

void MainFrame::refreshMenu(bool newGame)
{
	const MainButton playing[] = { PLAY_GAME, LOAD_ROM, CURRENT_ROM, SETTINGS, CREDITS, RETURN_TO_RIFTWII, QUIT };
	const MainButton idle[] = { LOAD_ROM, SETTINGS, CREDITS, RETURN_TO_RIFTWII, QUIT };
	const MainButton* order = hasLoadedROM ? playing : idle;
	const int count = hasLoadedROM ? NUM_MAIN_BUTTONS : sizeof(idle) / sizeof(idle[0]);
	menu::Cursor& cursor = menu::Cursor::getInstance();
	for (ButtonInfo& item : FRAME_BUTTONS)
	{
		cursor.removeComponent(this, item.button);
		item.button->setVisible(false);
		item.button->setActive(false);
	}

	for (int i = 0; i < count; ++i)
	{
		menu::Button* button = FRAME_BUTTONS[order[i]].button;
		const int previous = (i + count - 1) % count;
		const int next = (i + 1) % count;
		const float y = hasLoadedROM ? firstRowY + i * 48 : 110 + i * 56 + (i >= 3 ? 16 : 0);
		button->setVisible(true);
		button->setActive(true);
		button->setPosition(buttonX, y);
		button->setNextFocus(menu::Focus::DIRECTION_UP, FRAME_BUTTONS[order[previous]].button);
		button->setNextFocus(menu::Focus::DIRECTION_DOWN, FRAME_BUTTONS[order[next]].button);
		cursor.addComponent(this, button, buttonX, buttonX + buttonWidth, y, y + buttonHeight);
	}
	if (newGame || !getDefaultFocus() || !getDefaultFocus()->isVisible())
		setDefaultFocus(FRAME_BUTTONS[order[0]].button);
}

MainFrame::~MainFrame()
{
	for (int i = 0; i < NUM_MAIN_BUTTONS; i++)
	{
		menu::Cursor::getInstance().removeComponent(this, FRAME_BUTTONS[i].button);
		delete FRAME_BUTTONS[i].button;
	}
	delete inputStatusBar;
}

extern MenuContext *pMenuContext;

void Func_LoadROM()
{
	pMenuContext->setActiveFrame(MenuContext::FRAME_LOADROM);
}

void Func_CurrentROM()
{
	if(!hasLoadedROM)
	{
		menu::MessageBox::getInstance().setMessage("Please load a ROM first");
		return;
	}

	pMenuContext->setActiveFrame(MenuContext::FRAME_CURRENTROM);
}

void Func_Settings()
{
	pMenuContext->setActiveFrame(MenuContext::FRAME_SETTINGS,SettingsFrame::SUBMENU_GENERAL);
}

void Func_Credits()
{
	// Rift64: short and grouped so it fits one panel; the full list of
	// sources and licenses is in the file headers and release/CREDITS-images.md.
	static const char credits[] =
		"Rift64 " RIFT64_VERSION "\n"
		"by KakarottoCake\n"
		"\n"
		"Based on not64 by Extrems' Corner.org\n"
		"Wii64 by tehpola, sepp256 and emu_kidid\n"
		"Mupen64 and Mupen64Plus contributors\n"
		"Menu art: drmr. Controller photo: Evan-Amos\n"
		"libogc2, devkitPPC and Team Twiizers\n"
		"Reports: RiftWii and BearSSL by Thomas Pornin\n"
		"GameCube adapter: wup-028-bslug by Alex Chadwick\n"
		"\n"
		"Build " __DATE__ "";
	menu::MessageBox::getInstance().setMessage(credits);
}

extern char shutdown;

void Func_ExitToLoader()
{
	if(menu::MessageBox::getInstance().askMessage("Exit Rift64 and return to the loader?"))
		shutdown = 2;
}

// Rift64: back to RiftWii itself, whatever loader started this emulator.
// Gui::draw fades out and calls rift64_return_to_riftwii (shutdown 3).
void Func_ReturnToRiftWii()
{
	if(!rift64_riftwii_found())
	{
		menu::MessageBox::getInstance().setMessage("RiftWii wasn't found: no apps/riftwii/boot.dol on the SD card or USB drive, and no RiftWii channel.");
		return;
	}
	if(menu::MessageBox::getInstance().askMessage("Return to RiftWii?"))
		shutdown = 3;
}

extern "C" {
void cpu_init();
void cpu_deinit();
}

extern "C" {
void pauseAudio(void);  void pauseInput(void);
void resumeAudio(void); void resumeInput(void);
int go(void);
}

extern char menuActive;
extern char autoSave;
extern BOOL sramWritten;
extern BOOL eepromWritten;
extern BOOL mempakWritten;
extern BOOL flashramWritten;
extern "C" unsigned int usleep(unsigned int us);

extern char launchedByRiftWii;

void Func_PlayGame()
{
	bool saveFailed = false;
	if(!hasLoadedROM)
	{
		menu::MessageBox::getInstance().setMessage("Please load a ROM first");
		return;
	}
	
	//Wait until 'A' button released before play/resume game
	menu::Cursor::getInstance().setFreezeAction(true);
	menu::Focus::getInstance().setFreezeAction(true);
	int buttonHeld = 1;
	while(buttonHeld)
	{
		buttonHeld = 0;
		menu::Gui::getInstance().draw();
		for (int i=0; i<4; i++)
		{
			if((u16)menu::Input::getInstance().gcButtonsHeld(i)) buttonHeld++;
#ifdef HW_RVL
			if(WPAD_ButtonsHeld(i)) buttonHeld++;
#endif
		}
	}
	menu::Cursor::getInstance().setFreezeAction(false);
	menu::Focus::getInstance().setFreezeAction(false);

	menu::Gui::getInstance().gfx->clearEFB((GXColor){0, 0, 0, 0xFF}, 0x000000);
	report::log(report::Play, count_per_op);
	pause_netinit_thread();
	pauseRemovalThread();
	resumeAudio();
	resumeInput();
	menuActive = 0;
#ifdef DEBUGON
	_break();
#endif
	new_frame();
	new_vi();
#ifdef RIFT64_PROFILE
	rift64_profile_start();
#endif
	const bool started = go();
#ifdef RIFT64_PROFILE
	rift64_profile_finish();
#endif
#ifdef DEBUGON
	_break();
#endif
	menuActive = 1;
	pauseInput();
	pauseAudio();
	report::log(started ? report::Pause : report::StartFailed, int(Timers.vis * 10));

  if(started && autoSave==AUTOSAVE_ENABLE) {
    if(flashramWritten || sramWritten || eepromWritten || mempakWritten) {  //something needs saving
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
		report::log(result == amountSaves ? report::AutoSaved : report::SaveFailed, result);
    	if (result==amountSaves) {  //saved all of them ok	
    		switch (nativeSaveDevice)
    		{
    			case NATIVESAVEDEVICE_SD:
    				menu::MessageBox::getInstance().fadeMessage("Automatically saved to SD card");
    				break;
    			case NATIVESAVEDEVICE_FAT:
    				menu::MessageBox::getInstance().fadeMessage("Automatically saved to USB drive");
    				break;
    			case NATIVESAVEDEVICE_CARDA:
    				menu::MessageBox::getInstance().fadeMessage("Automatically saved to Memory Card A");
    				break;
    			case NATIVESAVEDEVICE_CARDB:
    				menu::MessageBox::getInstance().fadeMessage("Automatically saved to Memory Card B");
    				break;
    		}
    		flashramWritten = sramWritten = eepromWritten = mempakWritten = 0;  //nothing new written since save
  		}
  	  else		
  	  {
  	    menu::MessageBox::getInstance().setMessage("Failed to save game"); //one or more failed to save
  	    saveFailed = true;
  	  }
      
    }
  }

	continueRemovalThread();
	resume_netinit_thread();
	if(!started)
	{
		menu::MessageBox::getInstance().setMessage("Not enough memory for the recompiler. Select Pure Interpreter in Settings to play.");
		return;
	}
	FRAME_BUTTONS[PLAY_GAME].label = FRAME_STRINGS[6];
	pMenuContext->getFrame(MenuContext::FRAME_MAIN)->setDefaultFocus(FRAME_BUTTONS[PLAY_GAME].button);
	menu::Cursor::getInstance().clearCursorFocus();
	menu::Focus::getInstance().clearPrimaryFocus();
	// Rift64: a game RiftWii started goes back to RiftWii when the player
	// leaves it, after its save; a failed save stays here to be seen.
#ifdef RIFT64
	if (ROMCache_take_read_error())
	{
		report::log(report::ReadFailed);
		menu::MessageBox::getInstance().setMessage("Could not read the ROM. Check the SD card or USB drive and reload the game.");
		return;
	}
#endif
	if (savestates_failed()) {
		report::log(report::StateFailed);
		menu::MessageBox::getInstance().setMessage("Could not write the save state. Check the save device.");
		return;
	}
	if(launchedByRiftWii && !saveFailed) shutdown = 3;
}

void Func_SetPlayGame()
{
	FRAME_BUTTONS[PLAY_GAME].label = FRAME_STRINGS[5];
}

/**
 * Wii64 - LoadRomFrame.cpp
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
#include "LoadRomFrame.h"
#include "MenuRow.h"
#include "../libgui/IPLFont.h"
#include "../libgui/MenuSkin.h"
#include "../libgui/Button.h"
#include "../libgui/FocusManager.h"
#include "../libgui/CursorManager.h"
#include "../libgui/MessageBox.h"

extern "C" {
#include "../fileBrowser/fileBrowser.h"
#include "../fileBrowser/fileBrowser-libfat.h"
#include "../fileBrowser/fileBrowser-SMB.h"
#include "../fileBrowser/fileBrowser-DVD.h"
#include "../fileBrowser/fileBrowser-CARD.h"
#ifdef WII
#include "../fileBrowser/fileBrowser-WiiFS.h"
#endif
}

void Func_LoadFromSD();
void Func_LoadFromFAT();
void Func_LoadFromDVD();
void Func_LoadFromSMB();
void Func_ReturnFromLoadRomFrame();

namespace {
MenuRow sources[4];
const char* const labels[] = { "SD Card", "USB Drive", "DVD", "Network Share" };
const char* const locations[] = { "/rift64/roms", "/rift64/roms", "Disc drive", "SMB" };
const ButtonFunc browse[] = { Func_LoadFromSD, Func_LoadFromFAT, Func_LoadFromDVD, Func_LoadFromSMB };
}

LoadRomFrame::LoadRomFrame()
{
	for (int i = 0; i < 4; ++i)
	{
		sources[i].init(this, 76, 134 + 60 * i, 488, 46, browse[i], Func_ReturnFromLoadRomFrame, 0.91f);
		sources[i].set(locations[i], labels[i]);
	}
	for (int i = 0; i < 4; ++i)
		sources[i].link(sources[(i + 3) % 4].button, sources[(i + 1) % 4].button, nullptr, nullptr);
	setDefaultFocus(sources[0].button);
	setBackFunc(Func_ReturnFromLoadRomFrame);
	setEnabled(true);
}

LoadRomFrame::~LoadRomFrame()
{
	for (MenuRow& source : sources) source.destroy(this);
}

void LoadRomFrame::drawChildren(menu::Graphics& gfx)
{
	if (!isVisible()) return;
	Frame::drawChildren(gfx);
	menu::IplFont& font = menu::IplFont::getInstance();
	font.drawInit(menu::skin::Ink);
	font.drawString(320, 101, "Where are your games?", 0.94f, true);
	font.drawInit(menu::skin::MutedInk);
	font.drawString(320, 394, "Select a device to browse its folders.", 0.78f, true);
}

extern MenuContext *pMenuContext;
extern char romPath[];
extern void fileBrowserFrame_OpenDirectory(fileBrowser_file* dir);
extern void fileBrowserFrame_AutoLoadFile(char* path);

void Func_LoadFromAuto()
{
	if (!strlen(&romPath[0])) return;
	// Rift64: the path is copied into a file entry's name (128 bytes).
	if (strlen(&romPath[0]) >= sizeof(topLevel_libfat_Auto.name)) return;
#ifdef HW_RVL
	if (!strncmp(&romPath[0], "usb", 3) && (romPath[3] == ':' || (isdigit(romPath[3]) && romPath[4] == ':')))
		memcpy(romPath, "fat", 3);
#endif
	strcpy(topLevel_libfat_Auto.name, &romPath[0]);
	char *sep = strrchr(topLevel_libfat_Auto.name, '/');
	if (sep)
		*sep = '\0';

	// Change all the romFile pointers
	romFile_topLevel = &topLevel_libfat_Auto;
	romFile_readDir  = fileBrowser_libfat_readDir;
	romFile_readFile = fileBrowser_libfatROM_readFile;
	romFile_seekFile = fileBrowser_libfat_seekFile;
	romFile_init     = fileBrowser_libfat_init;
	romFile_deinit   = fileBrowser_libfatROM_deinit;
	// Make sure the romFile system is ready before we browse the filesystem
	romFile_init( romFile_topLevel );

	fileBrowserFrame_OpenDirectory(romFile_topLevel);
	fileBrowserFrame_AutoLoadFile(romPath);
}

void Func_LoadFromSD()
{
	// Deinit any existing romFile state
	if(romFile_deinit) romFile_deinit( romFile_topLevel );
	// Change all the romFile pointers
	romFile_topLevel = &topLevel_libfat_Default;
	romFile_readDir  = fileBrowser_libfat_readDir;
	romFile_readFile = fileBrowser_libfatROM_readFile;
	romFile_seekFile = fileBrowser_libfat_seekFile;
	romFile_init     = fileBrowser_libfat_init;
	romFile_deinit   = fileBrowser_libfatROM_deinit;
	// Make sure the romFile system is ready before we browse the filesystem
	romFile_deinit( romFile_topLevel );
	romFile_init( romFile_topLevel );

	pMenuContext->setActiveFrame(MenuContext::FRAME_FILEBROWSER);
	fileBrowserFrame_OpenDirectory(romFile_topLevel);
}

void Func_LoadFromFAT()
{
	// Deinit any existing romFile state
	if(romFile_deinit) romFile_deinit( romFile_topLevel );
	// Change all the romFile pointers
	romFile_topLevel = &topLevel_libfat;
	romFile_readDir  = fileBrowser_libfat_readDir;
	romFile_readFile = fileBrowser_libfatROM_readFile;
	romFile_seekFile = fileBrowser_libfat_seekFile;
	romFile_init     = fileBrowser_libfat_init;
	romFile_deinit   = fileBrowser_libfatROM_deinit;
	// Make sure the romFile system is ready before we browse the filesystem
	romFile_deinit( romFile_topLevel );
	romFile_init( romFile_topLevel );

	pMenuContext->setActiveFrame(MenuContext::FRAME_FILEBROWSER);
	fileBrowserFrame_OpenDirectory(romFile_topLevel);
}

void Func_LoadFromDVD()
{
	// Deinit any existing romFile state
	if(romFile_deinit) romFile_deinit( romFile_topLevel );
	// Change all the romFile pointers
	romFile_topLevel = &topLevel_DVD;
	romFile_readDir  = fileBrowser_DVD_readDir;
	romFile_readFile = fileBrowser_DVD_readFile;
	romFile_seekFile = fileBrowser_DVD_seekFile;
	romFile_init     = fileBrowser_DVD_init;
	romFile_deinit   = fileBrowser_DVD_deinit;
	// Make sure the romFile system is ready before we browse the filesystem
	romFile_init( romFile_topLevel );

	pMenuContext->setActiveFrame(MenuContext::FRAME_FILEBROWSER);
	fileBrowserFrame_OpenDirectory(romFile_topLevel);
}

void Func_LoadFromSMB()
{
	// Deinit any existing romFile state
	if(romFile_deinit) romFile_deinit( romFile_topLevel );
	// Change all the romFile pointers
	romFile_topLevel = &topLevel_SMB;
	romFile_readDir  = fileBrowser_SMB_readDir;
	romFile_readFile = fileBrowser_SMB_readFile;
	romFile_seekFile = fileBrowser_SMB_seekFile;
	romFile_init     = fileBrowser_SMB_init;
	romFile_deinit   = fileBrowser_SMB_deinit;
	// Make sure the romFile system is ready before we browse the filesystem
	romFile_init( romFile_topLevel );
	
	pMenuContext->setActiveFrame(MenuContext::FRAME_FILEBROWSER);
	fileBrowserFrame_OpenDirectory(romFile_topLevel);
}

void Func_ReturnFromLoadRomFrame()
{
	pMenuContext->setActiveFrame(MenuContext::FRAME_MAIN);
}

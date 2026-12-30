/**
 * Wii64 - FileBrowserFrame.cpp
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

#include "../rift64_compat.h" /* Rift64: libogc2 */
#include <cstdlib>
#include "MenuContext.h"
#include "FileBrowserFrame.h"
#include "MenuRow.h"
#include "../libgui/IPLFont.h"
#include "../libgui/MenuSkin.h"
#include "../libgui/Button.h"
#include "../libgui/MessageBox.h"
#include "../libgui/FocusManager.h"
#include "../libgui/InputManager.h"
#include "../libgui/CursorManager.h"

extern "C" {
#include "../fileBrowser/fileBrowser.h"
#include "../fileBrowser/fileBrowser-libfat.h"
#include "../fileBrowser/fileBrowser-DVD.h"
#include "../fileBrowser/fileBrowser-CARD.h"
#include "../fileBrowser/fileBrowser-SMB.h"
#include "../main/rom.h"
#include "../main/gc_dvd.h"
#include "../main/ROM-Cache.h"
#include "../main/wii64config.h"
}

extern MenuContext* pMenuContext;
extern BOOL hasLoadedROM;
extern char launchedByRiftWii;
extern int autoLoadedSave;
int loadROM(fileBrowser_file*);
bool SaveBeforeSwitch();
void Func_PlayGame();
void Func_SetPlayGame();
void fileBrowserFrame_OpenDirectory(fileBrowser_file* dir);

namespace {
constexpr int pageSize = 10;
MenuRow entries[pageSize];
MenuRow previousPage;
MenuRow nextPage;
char labels[pageSize][FILE_BROWSER_MAX_PATH_LEN + 12];
char folder[FILE_BROWSER_MAX_PATH_LEN];
fileBrowser_file* items = nullptr;
int itemCount = 0;
int page = 0;
int pages = 0;

const char* fileName(const char* path)
{
	const char* result = path;
	for (const char* p = path; *p; ++p)
		if (*p == '/' || *p == '\\') result = p + 1;
	return result;
}

void back()
{
	pMenuContext->setActiveFrame(MenuContext::FRAME_LOADROM);
}

void loadEntry(int index)
{
	if (index < 0 || index >= itemCount) return;
	if (items[index].attr & FILE_BROWSER_ATTR_DIR)
	{
		// Opening the new folder releases the listing that owns this entry.
		fileBrowser_file dir = items[index];
		if (!strcmp(fileName(dir.name), "..") && romFile_readDir == fileBrowser_libfat_readDir)
		{
			// Keep paths short when going up and down the same folders.
			char* last = strrchr(dir.name, '/');
			if (last) *last = 0;
			last = strrchr(dir.name, '/');
			if (last) *last = 0;
		}
		fileBrowserFrame_OpenDirectory(&dir);
		menu::Focus::getInstance().clearPrimaryFocus();
		return;
	}

	// The previous game is closed even if the new file turns out to be invalid.
	if (hasLoadedROM && !SaveBeforeSwitch())
	{
		pMenuContext->setActiveFrame(MenuContext::FRAME_MAIN);
		return;
	}
	const int result = loadROM(&items[index]);
	if (result)
	{
		const char* error = "Could not load this game.";
		if (result == ROM_CACHE_ERROR_READ) error = "Could not read the ROM.";
		if (result == ROM_CACHE_NEEDS_RAW_FAT) error = "This large ROM needs an uncompressed file on SD or USB.";
		if (result == ROM_CACHE_INVALID_ROM) error = "This file is not a supported ROM.";
		menu::MessageBox::getInstance().setMessage(error);
		return;
	}

	// The home panel already shows the new game. Leave Play Game selected.
	pMenuContext->setActiveFrame(MenuContext::FRAME_MAIN);
	Func_SetPlayGame();
	if (skipMenu || launchedByRiftWii)
		Func_PlayGame();
	else if (autoLoadedSave != NATIVESAVEDEVICE_NONE)
		menu::MessageBox::getInstance().fadeMessage("Game save loaded");
	autoLoadedSave = NATIVESAVEDEVICE_NONE;
}

void selectEntry()
{
	for (int i = 0; i < pageSize; ++i)
		if (entries[i].button->getFocus())
		{
			loadEntry(page * pageSize + i);
			return;
		}
}

void fillPage()
{
	const int start = page * pageSize;
	const int count = itemCount - start < pageSize ? itemCount - start : pageSize;
	previousPage.show(page > 0);
	nextPage.show(page + 1 < pages);
	int first = 0;
	for (int i = 0; i < pageSize; ++i)
	{
		MenuRow& row = entries[i];
		row.show(i < count);
		if (i >= count) continue;
		const fileBrowser_file& item = items[start + i];
		const char* name = fileName(item.name);
		const bool folderEntry = item.attr & FILE_BROWSER_ATTR_DIR;
		if (folderEntry && !strcmp(name, ".."))
		{
			snprintf(labels[i], sizeof(labels[i]), "Up one folder");
			if (i == 0 && count > 1) first = 1;
		}
		else
			snprintf(labels[i], sizeof(labels[i]), "%s%s", folderEntry ? "[Folder]  " : "", name);
		row.text = labels[i];
		row.button->setLabelColor(folderEntry ? menu::skin::AccentInk : menu::skin::Ink);
		row.link(count > 1 ? entries[(i + count - 1) % count].button : nullptr,
		         count > 1 ? entries[(i + 1) % count].button : nullptr,
		         page > 0 ? previousPage.button : nullptr,
		         page + 1 < pages ? nextPage.button : nullptr);
	}
	menu::Button* landing = entries[first].button;
	previousPage.link(nullptr, nullptr, nullptr, landing);
	nextPage.link(nullptr, nullptr, landing, nullptr);
	pMenuContext->getFrame(MenuContext::FRAME_FILEBROWSER)->setDefaultFocus(landing);
}

void turnPage(int change)
{
	if (pages < 2) return;
	page = (page + change + pages) % pages;
	fillPage();
	menu::Focus::getInstance().clearPrimaryFocus();
}

void goBackPage() { turnPage(-1); }
void goForwardPage() { turnPage(1); }

static int dir_comparator(const void* _x, const void* _y){
	const fileBrowser_file* x = (const fileBrowser_file*)_x;
	const fileBrowser_file* y = (const fileBrowser_file*)_y;
	int xIsDir = x->attr & FILE_BROWSER_ATTR_DIR;
	int yIsDir = y->attr & FILE_BROWSER_ATTR_DIR;
	// Directories go on top, otherwise alphabetical
	if(xIsDir != yIsDir)
		return yIsDir - xIsDir;
	else
		return strcasecmp(x->name, y->name);
}

void showDirectoryError(int code)
{
	const char* message = "Could not open this folder. Check the device and folder name.";
	switch (code)
	{
		case 0: message = "This folder is empty."; break;
		case NO_HW_ACCESS: message = "The disc drive is unavailable."; break;
		case NO_DISC: message = "Insert a disc and try again."; break;
		case SMB_NETINITERR: message = "The network is still starting. Try again shortly."; break;
		case SMB_SMBCFGERR: message = "Set up an SMB share in settings.cfg first."; break;
		case SMB_SMBERR: message = "Could not connect to the network share."; break;
	}
	back();
	menu::MessageBox::getInstance().setMessage(message);
}
}

FileBrowserFrame::FileBrowserFrame()
{
	previousPage.init(this, 48, 239, 70, 38, goBackPage, back, 0.82f);
	nextPage.init(this, 522, 239, 70, 38, goForwardPage, back, 0.82f);
	previousPage.set("Prev");
	nextPage.set("Next");
	for (int i = 0; i < pageSize; ++i)
	{
		entries[i].init(this, 128, 107 + 31 * i, 384, 27, selectEntry, back, 0.82f);
		entries[i].button->setLabelMode(menu::Button::LABEL_SCROLLONFOCUS);
		entries[i].button->setLabelScissor(12);
	}
	setDefaultFocus(entries[0].button);
	setBackFunc(back);
	setEnabled(true);
}

FileBrowserFrame::~FileBrowserFrame()
{
	for (MenuRow& row : entries) row.destroy(this);
	previousPage.destroy(this);
	nextPage.destroy(this);
	free(items);
	items = nullptr;
}

void FileBrowserFrame::drawChildren(menu::Graphics& gfx)
{
	if (!isVisible()) return;
	const int step = pageButtons.step();
	if (step && menu::Focus::getInstance().getCurrentFrame() == this) turnPage(step);
	Frame::drawChildren(gfx);

	menu::IplFont& font = menu::IplFont::getInstance();
	font.drawInit(menu::skin::AccentInk);
	char counter[36];
	snprintf(counter, sizeof(counter), "Page %d / %d", page + 1, pages);
	const int right = 592 - font.getStringWidth(counter, 0.78f);
	font.drawString(right, 77, counter, 0.78f, false);
	font.drawInit(menu::skin::Ink);
	const char* path = folder;
	while (*path && font.getStringWidth(path, 0.8f) > right - 85) ++path;
	if (path != folder) font.drawString(48, 77, "...", 0.8f, false);
	font.drawString(path == folder ? 48 : 67, 77, path, 0.8f, false);
}

void fileBrowserFrame_OpenDirectory(fileBrowser_file* dir)
{
	free(items);
	items = nullptr;
	itemCount = romFile_readDir(dir, &items);
	page = 0;
	pages = 0;
	if (itemCount > 0)
	{
		int kept = 0;
		for (int i = 0; i < itemCount; ++i)
		{
			if ((items[i].attr & FILE_BROWSER_ATTR_DIR) && !strcmp(fileName(items[i].name), ".")) continue;
			if (i != kept) items[kept] = items[i];
			++kept;
		}
		itemCount = kept;
	}
	if (itemCount <= 0)
	{
		free(items);
		items = nullptr;
		showDirectoryError(itemCount);
		return;
	}
	snprintf(folder, sizeof(folder), "%s", dir->name);
	if (!strncmp(folder, "fat:", 4)) memcpy(folder, "usb", 3);
	if (!*folder) snprintf(folder, sizeof(folder), "DVD");
	qsort(items, itemCount, sizeof(fileBrowser_file), dir_comparator);
	pages = (itemCount + pageSize - 1) / pageSize;
	fillPage();
}

void fileBrowserFrame_AutoLoadFile(char* path)
{
	for (int i = 0; i < itemCount; ++i)
	{
		if (!strcasecmp(items[i].name, path))
		{
			loadEntry(i);
			return;
		}
	}
}

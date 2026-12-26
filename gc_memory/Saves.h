/**
 * Wii64 - Saves.h
 * Copyright (C) 2007, 2008, 2009 Mike Slegeir
 * 
 * Defines/globals for saving files
 *
 * Wii64 homepage: http://www.emulatemii.com
 * email address: tehpola@gmail.com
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


#ifndef SAVES_H
#define SAVES_H

#include "../fileBrowser/fileBrowser.h"

/*
extern char saveEnabled;
extern int  savetype;
extern char savepath[];

#define SELECTION_SLOT_A    0
#define SELECTION_SLOT_B    1
#define SELECTION_TYPE_SD   2
#define SELECTION_TYPE_MEM  0*/

enum { SAVE_EEPROM, SAVE_SRAM, SAVE_FLASH, SAVE_PAK };
void resetSaveProtection(void);
int writeNativeSave(int kind, fileBrowser_file* file, void* data, unsigned int length);
// Negative results identify unreadable game data (1), paks (2) or both.
int loadNativeSaves(fileBrowser_file* directory, int includePaks, int manual);
const char* nativeSaveWarning(int result, int manual);
void* sramData(void);
void* flashramData(void);


int saveEeprom(fileBrowser_file* savepath);


int saveMempak(fileBrowser_file* savepath);


int saveSram(fileBrowser_file* savepath);
void reset_sram(void);


int saveFlashram(fileBrowser_file* savepath);

#endif


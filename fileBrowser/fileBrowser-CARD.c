/**
 * Wii64 - fileBrowser-CARD.c
 * Copyright (C) 2007, 2008, 2009 emu_kidid
 * 
 * fileBrowser module for Nintendo Gamecube Memory Cards
 *
 * Wii64 homepage: http://www.emulatemii.com
 * email address:  emukidid@gmail.com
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


#include <stdio.h>
#include <string.h>
#include <gccore.h>
#include <malloc.h>
#include <ogc/card.h>
#include "fileBrowser.h"
#include "imagedata/mupenIcon.h"  //32x32 icon

unsigned char *SysArea = NULL;
void card_removed_cb(s32 chn, s32 result){ CARD_Unmount(chn); }

fileBrowser_file topLevel_CARD_SlotA =
	{ "\0", // file name
	  CARD_SLOTA, // slot
	  0, // offset
	  0, // size
	  FILE_BROWSER_ATTR_DIR
	 };

fileBrowser_file topLevel_CARD_SlotB =
	{ "\0", // file name
	  CARD_SLOTB, // slot
	  0, // offset
	  0, // size
	  FILE_BROWSER_ATTR_DIR
	 };
	 
int mount_card(int slot) {
  /* Pass company identifier and number */
  CARD_Init ("N64E", "OS");
	if(!SysArea) SysArea = memalign(32,CARD_WORKAREA);
  int Slot_error = CARD_Mount (slot, SysArea, card_removed_cb);
	return Slot_error;
}

int fileBrowser_CARD_readDir(fileBrowser_file* file, fileBrowser_file** dir){
  return 0; /* Not required, use IPL to delete/copy files */
}

int fileBrowser_CARD_seekFile(fileBrowser_file* file, unsigned int where, unsigned int type){
	if(type == FILE_BROWSER_SEEK_SET) file->offset = where;
	else if(type == FILE_BROWSER_SEEK_CUR) file->offset += where;
	else file->offset = file->size + where;
	
	return 0;
}

int fileBrowser_CARD_readFile(fileBrowser_file* file, void* buffer, unsigned int length){
	card_file card;
	int status = CARD_Open(file->discoffset, file->name, &card);
	if (status == CARD_ERROR_NOFILE) return FILE_BROWSER_ERROR_NO_FILE;
	if (status != CARD_ERROR_READY) return FILE_BROWSER_ERROR;
	const unsigned int header = 0x40 + sizeof(CARDIcon);
	int result = FILE_BROWSER_ERROR;
	if (card.len >= header + length) {
		char* data = memalign(32, card.len);
		if (data && CARD_Read(&card, data, card.len, 0) == CARD_ERROR_READY) {
			memcpy(buffer, data + header, length);
			result = length;
		}
		free(data);
	}
	CARD_Close(&card);
	return result;
}

// The card API has no rename. Reserve a new name and copy the complete
// old file before touching it. If it still cannot be read, leave it alone.
static int keepCardSave(int slot, const char* name, card_file* source){
	char old[CARD_FILENAMELEN+1];
	card_file copy;
	void* data = memalign(32, source->len);
	if (!data) return 0;
	int ok = 0;
	if (CARD_Read(source, data, source->len, 0) == CARD_ERROR_READY) {
		snprintf(old, sizeof(old), "%.28s.old", name);
		for (int i = 1; i <= 100; ++i) {
			int result = CARD_Create(slot, old, source->len, &copy);
			if (result == CARD_ERROR_READY) {
				ok = CARD_Write(&copy, data, source->len, 0) == CARD_ERROR_READY;
				CARD_Close(&copy);
				break;
			}
			if (result != CARD_ERROR_EXIST) break;
			snprintf(old, sizeof(old), "%.26s.old%d", name, i);
		}
	}
	free(data);
	return ok;
}

int fileBrowser_CARD_writeFile(fileBrowser_file* file, void* buffer, unsigned int length){
	card_file card;
	card_stat stats;
	int slot = file->discoffset;
	unsigned int sector;
	if (CARD_GetSectorSize(slot, &sector) != CARD_ERROR_READY || !sector)
		return FILE_BROWSER_ERROR;
	unsigned int size = length + sizeof(CARDIcon) + 0x40;
	size = (size + sector - 1) / sector * sector;
	char* data = memalign(32, size);
	if (!data) return FILE_BROWSER_ERROR;
	memset(data, 0, size);
	time_t now = time(NULL);
	snprintf(data, 32, "%s", ctime(&now));
	snprintf(data+0x20, 32, "%.31s", file->name);
	memcpy(data+0x40, CARDIcon, sizeof(CARDIcon));
	memcpy(data+0x40+sizeof(CARDIcon), buffer, length);

	int result = FILE_BROWSER_ERROR;
	int status = CARD_Open(slot, file->name, &card);
	if (status == CARD_ERROR_READY && ((file->attr & FILE_BROWSER_ATTR_KEEP_OLD) || card.len < size)) {
		int resize = card.len < size;
		if (!keepCardSave(slot, file->name, &card)) {
			CARD_Close(&card);
			status = CARD_ERROR_IOERROR;
		} else if (resize) {
			CARD_Close(&card);
			status = CARD_Delete(slot, file->name) == CARD_ERROR_READY ? CARD_ERROR_NOFILE : CARD_ERROR_IOERROR;
		}
	}
	if (status == CARD_ERROR_NOFILE)
		status = CARD_Create(slot, file->name, size, &card);
	if (status == CARD_ERROR_READY) {
		if (CARD_GetStatus(slot, card.filenum, &stats) == CARD_ERROR_READY) {
			stats.icon_fmt = 2;
			stats.icon_speed = 1;
			stats.comment_addr = 0;
			stats.banner_fmt = 0;
			stats.icon_addr = 0x40;
			if (CARD_SetStatus(slot, card.filenum, &stats) == CARD_ERROR_READY &&
			    CARD_Write(&card, data, size, 0) == CARD_ERROR_READY) {
				file->offset += length;
				result = length;
			}
		}
		CARD_Close(&card);
	}
	free(data);
	return result;
}

int fileBrowser_CARD_init(fileBrowser_file* file) {
	int slot = file->discoffset;
	return mount_card(slot); //mount via slot number
}

int fileBrowser_CARD_deinit(fileBrowser_file* file) {
	int slot = file->discoffset;
	CARD_Unmount(slot); //unmount via slot number
	if(SysArea){
  	free(SysArea); SysArea = NULL;
  }
	return 0;
}


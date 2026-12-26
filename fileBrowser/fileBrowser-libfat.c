/**
 * Wii64 - fileBrowser-libfat.c
 * Copyright (C) 2007, 2008, 2009 Mike Slegeir
 * Copyright (C) 2007, 2008, 2009 emu_kidid
 * 
 * fileBrowser for any devices using libfat
 *
 * Wii64 homepage: http://www.emulatemii.com
 * email address: tehpola@gmail.com
 *                emukidid@gmail.com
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


#include <fat.h>
#include <errno.h>
#include <sys/stat.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/dir.h>
#include "fileBrowser.h"
#include "../main/ata.h"
#include <sdcard/gcsd.h>

extern int stop;

#ifdef HW_RVL
#define DEVICE_REMOVAL_THREAD
#endif

#ifdef HW_RVL
#include <sdcard/wiisd_io.h>
#include <ogc/usbstorage.h>
static DISC_INTERFACE* frontsd = &__io_wiisd;
static DISC_INTERFACE* usb = &__io_usbstorage;
#else
#include <ogc/dvd.h>
static DISC_INTERFACE* gcloader = &__io_gcode;
#endif
static DISC_INTERFACE* ideexia = &__io_ataa;
static DISC_INTERFACE* ideexib = &__io_atab;
static DISC_INTERFACE* ideexic = &__io_ata1;

// Threaded insertion/removal detection
#define THREAD_SLEEP 100
#define CARD_A   1
#define CARD_B   2
#define CARD_C   3
#define GCLOADER 4
#define FRONTSD  3
#define USB      3
static lwp_t removalThread = LWP_THREAD_NULL;
static int rThreadRun = 0;
static int rThreadCreated = 0;
static char sdMounted  = 0;
static char sdNeedsUnmount  = 0;
static char fatMounted = 0;
static char fatNeedsUnmount = 0;

fileBrowser_file topLevel_libfat_Auto =
	{ "\0",
	  0,
	  0,
	  0,
	  FILE_BROWSER_ATTR_DIR
	 };

fileBrowser_file topLevel_libfat_Default =
	{ "sd:/rift64/roms", // file name
	  0, // sector
	  0, // offset
	  0, // size
	  FILE_BROWSER_ATTR_DIR
	 };
	 
fileBrowser_file topLevel_libfat =
	{ "fat:/rift64/roms", // file name
	  0, // sector
	  0, // offset
	  0, // size
	  FILE_BROWSER_ATTR_DIR
	 };

fileBrowser_file saveDir_libfat_Default =
	{ "sd:/rift64/saves",
	  0,
	  0,
	  0,
	  FILE_BROWSER_ATTR_DIR
	 };
	 
fileBrowser_file saveDir_libfat =
	{ "fat:/rift64/saves",
	  0,
	  0,
	  0,
	  FILE_BROWSER_ATTR_DIR
	 };

void continueRemovalThread()
{
#ifdef DEVICE_REMOVAL_THREAD 
  if(rThreadRun)
    return;
  rThreadRun = 1;
  LWP_ResumeThread(removalThread);
#endif
}

void pauseRemovalThread()
{
#ifdef DEVICE_REMOVAL_THREAD  
  if(!rThreadRun)
    return;
  rThreadRun = 0;

  // wait for thread to finish
  while(!LWP_ThreadIsSuspended(removalThread)) usleep(THREAD_SLEEP);
#endif
}

static int devsleep = 1*1000*1000;

static void *removalCallback (void *arg)
{
  while(devsleep > 0)
  {
    if(!rThreadRun)
      LWP_SuspendThread(removalThread);
      usleep(THREAD_SLEEP);
      devsleep -= THREAD_SLEEP;
  }

  while (1)
  {
#ifdef HW_RVL
    if(sdMounted==FRONTSD)
      if(!frontsd->isInserted(frontsd)) {
        sdNeedsUnmount=FRONTSD;
        sdMounted=0;
      }
    if(fatMounted==USB)
      if(!usb->isInserted(usb)) {
        fatNeedsUnmount=USB;
        fatMounted = 0;
      }
#endif      
      
    devsleep = 1000*1000; // 1 sec
    while(devsleep > 0)
    {
      if(!rThreadRun)
        LWP_SuspendThread(removalThread);
      usleep(THREAD_SLEEP);
      devsleep -= THREAD_SLEEP;
    }
  }
  return NULL;
}

void InitRemovalThread()
{
#ifdef DEVICE_REMOVAL_THREAD 
  LWP_CreateThread (&removalThread, removalCallback, NULL, NULL, 0, LWP_PRIO_NORMAL);
  rThreadCreated = 1;
#endif
}


int fileBrowser_libfat_readDir(fileBrowser_file* file, fileBrowser_file** dir){
  
	pauseRemovalThread();
	*dir = NULL;
	DIR* dp = opendir(file->name);
	if(!dp){
		continueRemovalThread();
		return FILE_BROWSER_ERROR;
	}

	int capacity = 0, count = 0;
	struct dirent* ent;
	while((ent = readdir(dp))){
		fileBrowser_file entry = {0};
		// A truncated path could open another game with the same prefix.
		int length = snprintf(entry.name, sizeof(entry.name), "%s/%s", file->name, ent->d_name);
		if(length < 0 || length >= (int)sizeof(entry.name))
			continue;
		struct stat status;
		if(stat(entry.name, &status) != 0)
			continue;

		if(count == capacity){
			capacity = capacity ? capacity * 2 : 16;
			fileBrowser_file* entries = realloc(*dir, capacity * sizeof(entry));
			if(!entries){
				free(*dir);
				*dir = NULL;
				count = FILE_BROWSER_ERROR;
				break;
			}
			*dir = entries;
		}
		entry.size = status.st_size;
		entry.attr = S_ISDIR(status.st_mode) ? FILE_BROWSER_ATTR_DIR : 0;
		(*dir)[count++] = entry;
	}

	closedir(dp);
	continueRemovalThread();
	return count;
}

int fileBrowser_libfat_seekFile(fileBrowser_file* file, unsigned int where, unsigned int type){
	if(type == FILE_BROWSER_SEEK_SET) file->offset = where;
	else if(type == FILE_BROWSER_SEEK_CUR) file->offset += where;
	else file->offset = file->size + where;
	
	return 0;
}

// Only the interval between the two renames leaves a backup without
// a primary file. A temporary file may still be incomplete.
const char* fileBrowser_libfat_saveSource(const char* name, char* backup){
	struct stat status;
	if(stat(name, &status) == 0 || errno != ENOENT)
		return name;
	snprintf(backup, FILE_BROWSER_MAX_PATH_LEN + 5, "%s.bak", name);
	return backup;
}

int fileBrowser_libfat_readFile(fileBrowser_file* file, void* buffer, unsigned int length){
	pauseRemovalThread();
	char backup[FILE_BROWSER_MAX_PATH_LEN + 5];
	FILE* f = fopen(fileBrowser_libfat_saveSource(file->name, backup), "rb");
	int result = FILE_BROWSER_ERROR;
	if (!f) {
		if (errno == ENOENT) result = FILE_BROWSER_ERROR_NO_FILE;
	} else {
		size_t bytes = fread(buffer, 1, length, f);
		if (fgetc(f) == EOF && !ferror(f)) {
			if (bytes == length)
				result = length;
			else if ((file->attr & FILE_BROWSER_ATTR_EEPROM4) && length == 2048 && bytes == 512) {
				// Other emulators often store only the bytes on the chip.
				memset((unsigned char*)buffer + bytes, 0xff, length - bytes);
				result = length;
			}
		}
		if (fclose(f) != 0) result = FILE_BROWSER_ERROR;
	}
	continueRemovalThread();
	return result;
}

// FAT cannot rename over an existing file. Keep the previous save until
// the complete replacement has its final name.
int fileBrowser_libfat_replaceSave(const char* name, const char* temporary){
	char backup[FILE_BROWSER_MAX_PATH_LEN + 5];
	snprintf(backup, sizeof(backup), "%s.bak", name);

	struct stat status;
	if(stat(name, &status) != 0)
		return errno == ENOENT && rename(temporary, name) == 0;
	if(!S_ISREG(status.st_mode))
		return 0;
	if(remove(backup) != 0 && errno != ENOENT)
		return 0;
	if(rename(name, backup) != 0)
		return 0;
	if(rename(temporary, name) != 0){
		rename(backup, name);
		return 0;
	}
	remove(backup);
	return 1;
}

static int preserveUnreadable(fileBrowser_file* file, unsigned int length){
	char backup[FILE_BROWSER_MAX_PATH_LEN + 5], old[FILE_BROWSER_MAX_PATH_LEN + 10];
	const char* source = fileBrowser_libfat_saveSource(file->name, backup);
	struct stat status;
	if (stat(source, &status) != 0) return errno == ENOENT;
	if (!S_ISREG(status.st_mode)) return 0;
	// Also protect short files when automatic loading was switched off.
	if (!(file->attr & FILE_BROWSER_ATTR_KEEP_OLD) && status.st_size == length)
		return 1;
	snprintf(old, sizeof(old), "%s.old", file->name);
	for (int i = 1; i <= 1000; ++i) {
		if (stat(old, &status) != 0)
			return errno == ENOENT && rename(source, old) == 0;
		snprintf(old, sizeof(old), "%s.old%d", file->name, i);
	}
	return 0;
}

int fileBrowser_libfat_writeFile(fileBrowser_file* file, void* buffer, unsigned int length){
	char temporary[FILE_BROWSER_MAX_PATH_LEN + 5];
	snprintf(temporary, sizeof(temporary), "%s.tmp", file->name);

	pauseRemovalThread();
	FILE* f = fopen(temporary, "wb");
	int written = 0;
	if(f){
		written = (!file->offset || fseek(f, file->offset, SEEK_SET) == 0) &&
		          fwrite(buffer, 1, length, f) == length && !ferror(f);
		if(fclose(f) != 0)
			written = 0;
		if(written)
			written = preserveUnreadable(file, length) && fileBrowser_libfat_replaceSave(file->name, temporary);
		if(written)
			file->offset += length;
		else
			remove(temporary);
	}
	continueRemovalThread();
	return written ? (int)length : FILE_BROWSER_ERROR;
}

/* call fileBrowser_libfat_init as much as you like for all devices
    - returns 0 on device not present/error
    - returns 1 on ok
*/
int fileBrowser_libfat_init(fileBrowser_file* f){
  
  int res = 0;
  
  if(!rThreadCreated) InitRemovalThread();
#ifdef HW_RVL
  if(!strncmp(f->name, "sd", 2)) {  //SD
    if(!sdMounted) {                //if there's nothing currently mounted
      pauseRemovalThread();
      if(sdNeedsUnmount==FRONTSD) {
        fatUnmount(f->name);
        sdNeedsUnmount = 0;
      }
#ifdef RIFT64
      // Keep more FAT-chain sectors resident during random ROM seeks. A Wii
      // SD sector is 512 bytes, so these 24 pages occupy 384 KiB.
      if(fatMount("sd", frontsd, 0, 24, 32)) {
#else
      if(fatMountSimple("sd", frontsd)) {
#endif
        sdMounted = FRONTSD;
        res = 1;
      }
      else if(fatMountSimple("sd", get_io_gcsdb())) {
        sdMounted = CARD_B;
        res = 1;
      }
      else if(fatMountSimple("sd", get_io_gcsda())) {
        sdMounted = CARD_A;
        res = 1;
      }
      continueRemovalThread();
    }
    else
      res = 1;
    if(res)
      mkdir("sd:/rift64", 0755);
  }
  else if(!strncmp(f->name, "fat", 3)) {
    if(!fatMounted) {
      pauseRemovalThread();
      if(fatNeedsUnmount==USB) {
        fatUnmount(f->name);
        fatNeedsUnmount=0;
      }
      usleep(devsleep);
      if(fatMountSimple("fat", usb)) {
        fatMounted = USB;
        res = 1;
      }
      else if(fatMountSimple("fat", ideexib)) {
        fatMounted = CARD_B;
        res = 1;
      }
      else if(fatMountSimple("fat", ideexia)) {
        fatMounted = CARD_A;
        res = 1;
      }
      continueRemovalThread();
    }
    else
      res = 1;
    if(res)
      mkdir("fat:/rift64", 0755);
  }
#else
  if(!strncmp(f->name, "sd", 2)) {
    if(!sdMounted) {
      if(fatMountSimple("sd", get_io_gcsd2())) {
        sdMounted = CARD_C;
        res = 1;
      }
      else if(fatMountSimple("sd", get_io_gcsdb())) {
        sdMounted = CARD_B;
        res = 1;
      }
      else if(fatMountSimple("sd", get_io_gcsda())) {
        sdMounted = CARD_A;
        res = 1;
      }
      else if(fatMounted != GCLOADER && fatMountSimple("sd", gcloader)) {
        sdMounted = GCLOADER;
        res = 1;
      }
    }
    else
      res = 1;
    if(res)
      mkdir("sd:/rift64", 0755);
  }
  else if(!strncmp(f->name, "fat", 3)) {
    if(!fatMounted) {
      if(sdMounted != GCLOADER && fatMountSimple("fat", gcloader)) {
        fatMounted = GCLOADER;
        res = 1;
      }
      else if(fatMountSimple("fat", ideexic)) {
        fatMounted = CARD_C;
        res = 1;
      }
      else if(fatMountSimple("fat", ideexib)) {
        fatMounted = CARD_B;
        res = 1;
      }
      else if(fatMountSimple("fat", ideexia)) {
        fatMounted = CARD_A;
        res = 1;
      }
    }
    else
      res = 1;
    if(res)
      mkdir("fat:/rift64", 0755);
  }
#endif
  if(res)
    mkdir(f->name, 0755);
  return res;
}

int fileBrowser_libfat_deinit(fileBrowser_file* f){
  //we can't support multiple device re-insertion
  //because there's no device removed callbacks
	return 0;
}


/* Special for ROM loading only */
static FILE* fd;
static unsigned int romFileOffset;

int fileBrowser_libfatROM_deinit(fileBrowser_file* f){
  pauseRemovalThread();
	if(fd)
		fclose(fd);
	fd = NULL;
	continueRemovalThread();
	
	return 0;
}
	
int fileBrowser_libfatROM_readFile(fileBrowser_file* file, void* buffer, unsigned int length){
	const bool inMenu = stop;
	if(inMenu)
		pauseRemovalThread();

	int bytes_read = FILE_BROWSER_ERROR;
	if(!fd) {
		fd = fopen(file->name, "rb");
		if(fd) {
			romFileOffset = 0;
			setvbuf(fd, NULL, _IOFBF, 32*1024);
		}
	}

	if(fd && (romFileOffset == file->offset || fseek(fd, file->offset, SEEK_SET) == 0)) {
		bytes_read = fread(buffer, 1, length, fd);
		if(ferror(fd)) {
			fclose(fd);
			fd = NULL;
			bytes_read = FILE_BROWSER_ERROR;
		} else {
			file->offset += bytes_read;
			romFileOffset = file->offset;
		}
	} else if(fd) {
		fclose(fd);
		fd = NULL;
	}

	if(inMenu)
		continueRemovalThread();
	return bytes_read;
}


/**
 * Mupen64 - pif.c
 * Copyright (C) 2002 Hacktarux
 *
 * Mupen64 homepage: http://mupen64.emulation64.com
 * email address: hacktarux@yahoo.fr
 *
 * If you want to contribute to the project please contact
 * me first (maybe someone is already making what you are
 * planning to do).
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
 * You should have received a copy of the GNU General Public
 * Licence along with this program; if not, write to the Free
 * Software Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139,
 * USA.
 *
**/

#include "../config.h"

#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#ifndef __WIN32__
#include "../main/winlnxdefs.h"
#else
#include <windows.h>
#endif

#include <ogc/card.h>
#include <ogc/si.h>
#include <ogc/machine/processor.h>

#ifdef USE_GUI
#include "../gui/GUI.h"
//#define PRINT GUI_print
#else
//#define PRINT printf
#endif

#include "memory.h"
#include "pif.h"
#include "n64_cic_nus_6105.h"
#include "../r4300/r4300.h"
#include "../r4300/interupt.h"
#include "../main/plugin.h"
#include "../main/guifuncs.h"
#include "../main/rom.h"
#include "../main/wii64config.h"
#include "../fileBrowser/fileBrowser.h"
#include "Saves.h"
#include <stdlib.h>

static unsigned char eeprom[0x800] __attribute__((aligned(32)));
#ifdef HW_RVL
#include "MEM2.h"
static unsigned char (*const mempack)[0x8000] = (unsigned char(*)[])(MEMPACK_LO);
#else //GC
static unsigned char mempack[4][0x8000] __attribute__((aligned(32)));
#endif

static unsigned long cic_challenge;

BOOL eepromWritten = FALSE;
BOOL mempakWritten = FALSE;
#define EEP_MC_OFFSET 0x1000

void check_input_sync(unsigned char *value);

extern BOOL sramWritten, flashramWritten;

// A read error can disappear before the next write, even on a full-size file.
static unsigned protectedFiles[4];

void resetSaveProtection(void)
{
	memset(protectedFiles, 0, sizeof(protectedFiles));
}

int writeNativeSave(int kind, fileBrowser_file* file, void* data, unsigned int length)
{
	unsigned* pending = &protectedFiles[(unsigned char)nativeSaveDevice & 3];
	if (*pending & (1u << kind))
		file->attr |= FILE_BROWSER_ATTR_KEEP_OLD;
	int result = saveFile_writeFile(file, data, length);
	if (result == (int)length)
		*pending &= ~(1u << kind);
	return result;
}

const char* nativeSaveWarning(int result, int manual)
{
	static char message[160];
	const char* what = result == -1 ? "game save" : result == -2 ? "Controller Pak save" : "game and Controller Pak saves";
	snprintf(message, sizeof(message), "Could not read the %s.\n%s", what,
	         manual ? "Nothing loaded. Your progress is unchanged." :
	         "When you save, the old file will be kept as .old.");
	return message;
}

int loadNativeSaves(fileBrowser_file* directory, int includePaks, int manual)
{
	struct Image {
		const char* extension;
		void* live;
		unsigned int size;
		BOOL* dirty;
		int enabled;
		void* copy;
	} images[] = {
		{rom_eeprom_extension(), eeprom, 0x800, &eepromWritten, rom_has_save_type(RIFT64_EEPROM_4K), NULL},
		{"sra", sramData(), 0x8000, &sramWritten, rom_has_save_type(RIFT64_SAVE_SRAM), NULL},
		{"fla", flashramData(), 0x20000, &flashramWritten, rom_has_save_type(RIFT64_SAVE_FLASHRAM), NULL},
		{"mpk", mempack, 4 * 0x8000, &mempakWritten, includePaks, NULL}
	};
	const unsigned int count = sizeof(images) / sizeof(images[0]);
	int loaded = 0, failed = 0;
	unsigned* pending = &protectedFiles[(unsigned char)nativeSaveDevice & 3];
	if (!directory) {
		*pending |= includePaks ? 15 : 7;
		return includePaks ? -3 : -1;
	}
	for (unsigned int i = 0; i < count; ++i) {
		struct Image* image = &images[i];
		if (!image->enabled) continue;
		fileBrowser_file file = *directory;
		file.offset = 0;
		snprintf(file.name, sizeof(file.name), "%s/%s%s.%s", directory->name,
		         rom_save_name(directory->name), saveregionstr(), image->extension);
		if (i == SAVE_EEPROM && ROM_SETTINGS.saveType != RIFT64_EEPROM_16K)
			file.attr |= FILE_BROWSER_ATTR_EEPROM4;
		image->copy = malloc(image->size);
		int bytes = image->copy ? saveFile_readFile(&file, image->copy, image->size) : FILE_BROWSER_ERROR;
		if (bytes == FILE_BROWSER_ERROR_NO_FILE && rom_save_name(directory->name) != ROM_SETTINGS.goodname) {
			fileBrowser_file legacy = *directory;
			legacy.offset = 0;
			legacy.attr = file.attr;
			snprintf(legacy.name, sizeof(legacy.name), "%s/%s%s.%s", directory->name,
			         ROM_SETTINGS.goodname, saveregionstr(), image->extension);
			bytes = saveFile_readFile(&legacy, image->copy, image->size);
			if (bytes == (int)image->size)
				writeNativeSave(i, &file, image->copy, image->size);
		}
		if (bytes == (int)image->size) {
			loaded = 1;
		} else {
			free(image->copy);
			image->copy = NULL;
			if (bytes != FILE_BROWSER_ERROR_NO_FILE) {
				failed |= i == SAVE_PAK ? 2 : 1;
				*pending |= 1u << i;
			}
		}
	}
	// A manual load commits the entire set together. At startup each
	// readable image must survive even when a different image is damaged.
	for (unsigned int i = 0; i < count; ++i) {
		if (!images[i].copy) continue;
		if (!manual || !failed) {
			memcpy(images[i].live, images[i].copy, images[i].size);
			*images[i].dirty = FALSE;
			*pending &= ~(1u << i);
		}
		free(images[i].copy);
	}
	return failed ? -failed : loaded;
}

extern long long gettime();
// Note: must be called after load
int saveEeprom(fileBrowser_file* savepath){
#ifdef RIFT64
	if (!rom_has_save_type(RIFT64_EEPROM_4K))
		return 0;
#endif
  if(!eepromWritten) return 0;
	fileBrowser_file saveFile;
	memcpy(&saveFile, savepath, sizeof(fileBrowser_file));
	memset(&saveFile.name[0],0,FILE_BROWSER_MAX_PATH_LEN);
#ifdef RIFT64
	snprintf(saveFile.name, sizeof(saveFile.name), "%s/%s%s.%s", savepath->name,
	         rom_save_name(savepath->name), saveregionstr(), rom_eeprom_extension());
#else
	sprintf((char*)saveFile.name,"%s/%s%s.eep",savepath->name,rom_save_name(savepath->name),saveregionstr());
#endif

	if(writeNativeSave(SAVE_EEPROM, &saveFile, eeprom, 0x800)!=0x800)
	  return -1;

	return 1;

}

void init_eeprom() {
  int i;
  for (i=0; i<0x800; i++) eeprom[i] = 0xff;
}

//#define DEBUG_PIF
#ifdef DEBUG_PIF
void print_pif()
{
   int i;
   for (i=0; i<(64/8); i++)
     printf("%x %x %x %x | %x %x %x %x\n",
	    PIF_RAMb[i*8+0], PIF_RAMb[i*8+1],PIF_RAMb[i*8+2], PIF_RAMb[i*8+3],
	    PIF_RAMb[i*8+4], PIF_RAMb[i*8+5],PIF_RAMb[i*8+6], PIF_RAMb[i*8+7]);
   getchar();
}
#endif

unsigned char byte2bcd(int n)
{
   n %= 100;
   return ((n / 10) << 4) | (n % 10);
}

void EepromCommand(BYTE *Command)
{
#ifdef RIFT64
   const u8 opcode = Command[2];
   if (opcode == 0 || opcode == 4 || opcode == 5)
   {
      if (!rom_has_save_type(RIFT64_EEPROM_4K) ||
          ((opcode == 4 || opcode == 5) && !ROM_SETTINGS.isEEPROM16k && Command[3] >= 64))
      {
         Command[1] |= 0x80;
         return;
      }
   }
#endif
   time_t curtime_time;
   struct tm curtime;
   switch (Command[2])
     {
      case 0: // check
	if (Command[1] != 3)
	  {
	     Command[1] |= 0x40;
	     if ((Command[1] & 3) > 0)
	       Command[3] = 0;
	     if ((Command[1] & 3) > 1)
	       Command[4] = ROM_SETTINGS.isEEPROM16k == 0 ? 0x80 : 0xc0;
	     if ((Command[1] & 3) > 2)
	       Command[5] = 0;
	  }
	else
	  {
	     Command[3] = 0;
	     Command[4] = ROM_SETTINGS.isEEPROM16k == 0 ? 0x80 : 0xc0;
	     Command[5] = 0;
	  }
	break;
      case 4: // read
	  {
	     memcpy(&Command[4], eeprom + Command[3]*8, 8);
	  }
	break;
      case 5: // write
	  {
	     eepromWritten = TRUE;
	     memcpy(eeprom + Command[3]*8, &Command[4], 8);
	  }
	break;
      case 6:
	  {
	     // RTCstatus query
	     Command[3] = 0x00;
	     Command[4] = 0x10;
	     Command[5] = 0x00;
	  }
	break;
      case 7:
	  {
	     // read RTC block
	     switch (Command[3]) {	// block number
		     case 0:
			     Command[4] = 0x00;
			     Command[5] = 0x02;
			     Command[12] = 0x00;
			     break;
		     case 2:
			     time(&curtime_time);
			     localtime_r(&curtime_time, &curtime);
			     Command[4] = byte2bcd(curtime.tm_sec);
			     Command[5] = byte2bcd(curtime.tm_min);
			     Command[6] = 0x80 + byte2bcd(curtime.tm_hour);
			     Command[7] = byte2bcd(curtime.tm_mday);
			     Command[8] = byte2bcd(curtime.tm_wday);
			     Command[9] = byte2bcd(curtime.tm_mon + 1);
			     Command[10] = byte2bcd(curtime.tm_year);
			     Command[11] = byte2bcd(curtime.tm_year / 100);
			     Command[12] = 0x00;	// status
			     break;
	     }
	  }
	break;
/*      default:
    break;
*///	printf("unknown command in EepromCommand : %x\n", Command[2]);
     }
}

void format_mempacks()
{
   unsigned char init[] =
     {
	0x81,0x01,0x02,0x03, 0x04,0x05,0x06,0x07, 0x08,0x09,0x0a,0x0b, 0x0c,0x0d,0x0e,0x0f,
	0x10,0x11,0x12,0x13, 0x14,0x15,0x16,0x17, 0x18,0x19,0x1a,0x1b, 0x1c,0x1d,0x1e,0x1f,
	0xff,0xff,0xff,0xff, 0x05,0x1a,0x5f,0x13, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00,
	0xff,0xff,0xff,0xff, 0xff,0xff,0xff,0xff, 0xff,0xff,0x01,0xff, 0x66,0x25,0x99,0xcd,
	0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00,
	0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00,
	0xff,0xff,0xff,0xff, 0x05,0x1a,0x5f,0x13, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00,
	0xff,0xff,0xff,0xff, 0xff,0xff,0xff,0xff, 0xff,0xff,0x01,0xff, 0x66,0x25,0x99,0xcd,
	0xff,0xff,0xff,0xff, 0x05,0x1a,0x5f,0x13, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00,
	0xff,0xff,0xff,0xff, 0xff,0xff,0xff,0xff, 0xff,0xff,0x01,0xff, 0x66,0x25,0x99,0xcd,
	0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00,
	0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00,
	0xff,0xff,0xff,0xff, 0x05,0x1a,0x5f,0x13, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00,
	0xff,0xff,0xff,0xff, 0xff,0xff,0xff,0xff, 0xff,0xff,0x01,0xff, 0x66,0x25,0x99,0xcd,
	0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00,
	0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00,
	0x00,0x71,0x00,0x03, 0x00,0x03,0x00,0x03, 0x00,0x03,0x00,0x03, 0x00,0x03,0x00,0x03
     };
   int i,j;
   for (i=0; i<4; i++)
     {
	for (j=0; j<0x8000; j+=2)
	  {
	     mempack[i][j] = 0;
	     mempack[i][j+1] = 0x03;
	  }
	memcpy(mempack[i], init, 272);
     }
}

unsigned char mempack_crc(unsigned char *data)
{
   int i;
   unsigned char CRC = 0;
   for (i=0; i<=0x20; i++)
     {
	int mask;
	for (mask = 0x80; mask >= 1; mask >>= 1)
	  {
	     int xor_tap = (CRC & 0x80) ? 0x85 : 0x00;
	     CRC <<= 1;
	     if (i != 0x20 && (data[i] & mask)) CRC |= 1;
	     CRC ^= xor_tap;
	  }
     }
   return CRC;
}

int saveMempak(fileBrowser_file* savepath){
  if(!mempakWritten) return 0;
	fileBrowser_file saveFile;
	memcpy(&saveFile, savepath, sizeof(fileBrowser_file));
	memset(&saveFile.name[0],0,FILE_BROWSER_MAX_PATH_LEN);
	sprintf((char*)saveFile.name,"%s/%s%s.mpk",savepath->name,rom_save_name(savepath->name),saveregionstr());

	if(writeNativeSave(SAVE_PAK, &saveFile, mempack, 0x8000 * 4)!=(0x8000*4))
	  return -1;

	return 1;
}

void native_ReadController(int Control, BYTE *Command)
{
	u32 level;
	_CPU_ISR_Disable(level);
	while (SI_Busy())
		_CPU_ISR_Flash(level);
	if (!(Command[1] & 0xC0) && SI_Transfer(Control, &Command[2], Command[0] & 0x3F, &Command[2 + (Command[0] & 0x3F)], Command[1] & 0x3F, NULL, 0))
	{
		u32 status = SI_Sync();
		if (status & SI_ERROR_NO_RESPONSE)
			Command[1] |= 0x80;
		if (status & (SI_ERROR_UNDER_RUN | SI_ERROR_OVER_RUN | SI_ERROR_COLLISION))
			Command[1] |= 0x40;
	}
	_CPU_ISR_Restore(level);
}

void internal_ReadController(int Control, BYTE *Command)
{
   switch (Command[2])
     {
      case 1:
	if (Controls[Control].Present)
	  {
	     BUTTONS Keys;
#ifdef VCR_SUPPORT
	     VCR_getKeys(Control, &Keys);
#else
	     getKeys(Control, &Keys);
#endif
	     *((unsigned long *)(Command + 3)) = Keys.Value;
#ifdef COMPARE_CORE
	     check_input_sync(Command+3);
#endif
	  }
	break;
      case 2: // read controller pack
	if (Controls[Control].Present)
	  {
	     if (Controls[Control].Plugin == PLUGIN_RAW)
	       if (controllerCommand != NULL) readController(Control, Command);
	  }
	break;
      case 3: // write controller pack
	if (Controls[Control].Present)
	  {
	     if (Controls[Control].Plugin == PLUGIN_RAW)
	       if (controllerCommand != NULL) readController(Control, Command);
	  }
	break;
     }
}

void internal_ControllerCommand(int Control, BYTE *Command)
{
   switch (Command[2])
     {
      case 0x00: // check
      case 0xFF:
	if ((Command[1] & 0x80))
	  break;
	if (Controls[Control].Present)
	  {
	     Command[3] = 0x05;
	     Command[4] = 0x00;
	     switch(Controls[Control].Plugin)
	       {
		case PLUGIN_MEMPAK:
		  Command[5] = 1;
		  break;
		case PLUGIN_RAW:
		  Command[5] = 1;
		  break;
		default:
		  Command[5] = 0;
		  break;
	       }
	  }
	else
	  Command[1] |= 0x80;
	break;
      case 0x01:
	if (!Controls[Control].Present)
	  Command[1] |= 0x80;
	break;
      case 0x02: // read controller pack
	if (Controls[Control].Present)
	  {
	     switch(Controls[Control].Plugin)
	       {
		case PLUGIN_MEMPAK:
		    {
		       int address = (Command[3] << 8) | Command[4];
		       if (address == 0x8001)
			 {
			    memset(&Command[5], 0, 0x20);
			    Command[0x25] = mempack_crc(&Command[5]);
			 }
		       else
			 {
			    address &= 0xFFE0;
			    if (address <= 0x7FE0)
			      {
				 	 memcpy(&Command[5], &mempack[Control][address], 0x20);
			      }
			    else
			      {
				 memset(&Command[5], 0, 0x20);
			      }
			    Command[0x25] = mempack_crc(&Command[5]);
			 }
		    }
		  break;
		case PLUGIN_RAW:
		  if (controllerCommand != NULL) controllerCommand(Control, Command);
		  break;
		default:
		  memset(&Command[5], 0, 0x20);
		  Command[0x25] = 0;
	       }
	  }
	else
	  Command[1] |= 0x80;
	break;
      case 0x03: // write controller pack
	if (Controls[Control].Present)
	  {
	     switch(Controls[Control].Plugin)
	       {
		case PLUGIN_MEMPAK:
		    {
		       int address = (Command[3] << 8) | Command[4];
		       if (address == 0x8001)
			 Command[0x25] = mempack_crc(&Command[5]);
		       else
			 {
			    address &= 0xFFE0;
			    if (address <= 0x7FE0)
			      {
	                 mempakWritten = TRUE;
					 memcpy(&mempack[Control][address], &Command[5], 0x20);
				 	 Command[0x25] = mempack_crc(&Command[5]);
			 }
		    }
		  break;
		case PLUGIN_RAW:
		  if (controllerCommand != NULL) controllerCommand(Control, Command);
		  break;
		default:
		  Command[0x25] = mempack_crc(&Command[5]);
	       }
       }
	  }
	else
	  Command[1] |= 0x80;
	break;
     }
}

void update_pif_write()
{
   char challenge[30], response[30];
   int i=0, channel=0;
#ifdef DEBUG_PIF
//   printf("write\n");
   print_pif();
#endif
   if (PIF_RAMb[0x3F] > 1)
     {
	switch (PIF_RAMb[0x3F])
	  {
	   case 0x02:
	     // format the 'challenge' message into 30 nibbles for X-Scale's CIC code
	     for (i = 0; i < 15; i++)
	     {
	       challenge[i*2] =   (PIF_RAMb[48+i] >> 4) & 0x0f;
	       challenge[i*2+1] =  PIF_RAMb[48+i]       & 0x0f;
	     }
	     // calculate the proper response for the given challenge (X-Scale's algorithm)
	     n64_cic_nus_6105(challenge, response, CHL_LEN - 2);
	     PIF_RAMb[46] = 0;
	     PIF_RAMb[47] = 0;
	     // re-format the 'response' into a byte stream
	     for (i = 0; i < 15; i++)
	     {
	       PIF_RAMb[48+i] = (response[i*2] << 4) + response[i*2+1];
	     }
	     // the last byte (2 nibbles) is always 0
	     PIF_RAMb[63] = 0;
	     break;
	   case 0x08:
	     PIF_RAMb[0x3F] = 0;
	     break;
/*	   default:
	   break;
//	     printf("error in update_pif_write : %x\n", PIF_RAMb[0x3F]);
*/	  }
	cic_challenge=1;
	return;
     }
   while (i<0x40)
     {
	switch(PIF_RAMb[i])
	  {
	   case 0x00:
	     channel++;
	     if (channel > 6) i=0x40;
	     break;
	   case 0xFF:
	     break;
	   default:
	     if (!(PIF_RAMb[i] & 0xC0))
	       {
		  if (channel < 4)
		    {
		       if (Controls[channel].Present &&
			   Controls[channel].RawData)
			 controllerCommand(channel, &PIF_RAMb[i]);
		       else if (padType[channel])
			 internal_ControllerCommand(channel, &PIF_RAMb[i]);
		    }
		  else if (channel == 4)
		    EepromCommand(&PIF_RAMb[i]);
	//	  else
	//	    printf("channel >= 4 in update_pif_write\n");
		  i += PIF_RAMb[i] + (PIF_RAMb[(i+1)] & 0x3F) + 1;
		  channel++;
	       }
	     else
	       i=0x40;
	  }
	i++;
     }
   cic_challenge=0;
   controllerCommand(-1, NULL);
#ifdef DEBUG_PIF
   print_pif();
#endif
}

void update_pif_read()
{
   int i=0, channel=0;
   if (cic_challenge) return;
#ifdef DEBUG_PIF
//   printf("read\n");
   print_pif();
#endif
   while (i<0x40)
     {
	switch(PIF_RAMb[i])
	  {
	   case 0x00:
	     channel++;
	     if (channel > 6) i=0x40;
	     break;
	   case 0xFE:
	     i = 0x40;
	     break;
	   case 0xFF:
	     break;
	   case 0xB4:
	   case 0x56:
	   case 0xB8:
	     break;
	   default:
	     if (!(PIF_RAMb[i] & 0xC0))
	       {
		  if (channel < 4)
		    {
		       if (Controls[channel].Present &&
			   Controls[channel].RawData)
			 readController(channel, &PIF_RAMb[i]);
		       else if (padType[channel])
			 internal_ReadController(channel, &PIF_RAMb[i]);
		       else
			 native_ReadController(padAssign[channel], &PIF_RAMb[i]);
		    }
		  i += PIF_RAMb[i] + (PIF_RAMb[(i+1)] & 0x3F) + 1;
		  channel++;
	       }
	     else
	       i=0x40;
	  }
	i++;
     }
   readController(-1, NULL);
#ifdef DEBUG_PIF
   print_pif();
#endif
}

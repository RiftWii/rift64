// SPDX-License-Identifier: GPL-2.0-or-later

#include "rift64_game_profile.h"
#include <ctype.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

char defaultSaveType;

static const char* profileRoot = "sd:/rift64";
static const char* const saveNames[] = {
	"Automatic", "EEPROM 4 kbit", "EEPROM 16 kbit", "SRAM", "FlashRAM", "None"
};
static const char* const countNames[] = {"auto", "1", "2", "3", "4"};
static const char* const saveKeys[] = {
	"auto", "eeprom4", "eeprom16", "sram", "flashram"
};

static char* trim(char* text)
{
	while (isspace((unsigned char)*text))
		++text;

	char* end = text + strlen(text);
	while (end > text && isspace((unsigned char)end[-1]))
		--end;
	*end = '\0';
	return text;
}

void rift64_profile_parse(FILE* input, Rift64GameProfile* profile)
{
	*profile = (Rift64GameProfile){0};
	char line[128];
	while (fgets(line, sizeof(line), input))
	{
		if (!strchr(line, '\n') && !feof(input))
		{
			int byte;
			do {
				byte = fgetc(input);
			} while (byte != '\n' && byte != EOF);
			continue;
		}

		char* assignment = trim(line);
		if (*assignment == '#' || *assignment == ';')
			continue;
		char* value = strchr(assignment, '=');
		if (!value)
			continue;
		*value++ = '\0';
		const char* key = trim(assignment);
		value = trim(value);
		if (strcmp(key, "CountPerOp") == 0)
		{
			// The supported profile range also covers the database's 4-cycle entries.
			if (value[0] >= '1' && value[0] <= '4' && value[1] == '\0')
				profile->countPerOp = value[0] - '0';
			else if (strcmp(value, "auto") == 0)
				profile->countPerOp = 0;
		}
		else if (strcmp(key, "SaveType") == 0)
		{
			for (unsigned int type = 0; type <= RIFT64_SAVE_FLASHRAM; ++type)
			{
				if (strcmp(value, saveKeys[type]) == 0)
				{
					profile->saveType = type;
					break;
				}
			}
		}
	}
}

Rift64GameProfile rift64_profile_resolve(Rift64GameProfile profile,
                                        const Rift64GameEntry* game,
                                        Rift64GameProfile defaults)
{
	if (!profile.countPerOp)
		profile.countPerOp = game && game->countPerOp ? game->countPerOp : defaults.countPerOp;
	if (!profile.saveType)
		profile.saveType = game && game->saveType ? game->saveType : defaults.saveType;
	return profile;
}

void rift64_profile_set_usb(bool usb)
{
	profileRoot = usb ? "fat:/rift64" : "sd:/rift64";
}

const char* rift64_profile_root(void)
{
	return profileRoot;
}

static void profile_path(char path[64], unsigned int crc1, unsigned int crc2, const char* suffix)
{
	snprintf(path, 64, "%s/games/%08X-%08X.cfg%s", profileRoot, crc1, crc2, suffix);
}

void rift64_profile_load(unsigned int crc1, unsigned int crc2, Rift64GameProfile* profile)
{
	char path[64];
	*profile = (Rift64GameProfile){0};
	profile_path(path, crc1, crc2, "");
	FILE* input = fopen(path, "r");
	if (!input && errno == ENOENT)
	{
		// Recover the prior profile if power failed during replacement.
		profile_path(path, crc1, crc2, ".bak");
		input = fopen(path, "r");
	}
	if (input)
	{
		rift64_profile_parse(input, profile);
		fclose(input);
	}
}

bool rift64_profile_save(unsigned int crc1, unsigned int crc2, Rift64GameProfile profile)
{
	if (profile.countPerOp > 4 || profile.saveType > RIFT64_SAVE_FLASHRAM)
		return false;

	char directory[32];
	snprintf(directory, sizeof(directory), "%s/games", profileRoot);
	if (mkdir(directory, 0755) != 0 && errno != EEXIST)
		return false;

	char path[64], temporary[64], backup[64];
	profile_path(path, crc1, crc2, "");
	profile_path(temporary, crc1, crc2, ".tmp");
	profile_path(backup, crc1, crc2, ".bak");

	FILE* output = fopen(temporary, "w");
	if (!output)
		return false;
	bool written = fprintf(output, "# Rift64 game settings\nCountPerOp=%s\nSaveType=%s\n",
	                       countNames[profile.countPerOp],
	                       saveKeys[profile.saveType]) >= 0;
	if (fclose(output) != 0)
		written = false;

	if (written)
	{
		struct stat existing;
		if (stat(path, &existing) == 0)
		{
			if (remove(backup) != 0 && errno != ENOENT)
				written = false;
			if (written && rename(path, backup) != 0)
				written = false;
		}
		else if (errno != ENOENT)
			written = false;
	}
	if (written && rename(temporary, path) == 0)
	{
		remove(backup);
		return true;
	}

	remove(temporary);
	return false;
}

const char* rift64_save_type_name(unsigned int type)
{
	return type <= RIFT64_SAVE_NONE ? saveNames[type] : saveNames[RIFT64_SAVE_AUTO];
}

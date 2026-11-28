// SPDX-License-Identifier: GPL-2.0-or-later
/* cc -std=c11 tools/tests/game_profile.c main/rift64_game_profile.c
 *    main/rift64_gamedb.c main/rift64_gamedb_find.c -o game-profile-test */

#include <assert.h>
#include <stdio.h>
#include "../../main/rift64_game_profile.h"

int main(void)
{
	FILE* file = tmpfile();
	assert(file);
	fputs("# ignored\r\nCountPerOp=4\r\n CountPerOp = 2 \r\nSaveType=sram\n", file);
	fputs("unknown=flashram\nno equals\nCountPerOp=9\nCountPerOp=-1\n", file);
	fputs("CountPerOp=3junk\nCountPerOp=00\nSaveType=eprom\n", file);
	for (int i = 0; i < 180; ++i)
		fputc('x', file);
	fputs("CountPerOp=1\nSaveType=eeprom16", file);
	rewind(file);

	Rift64GameProfile profile;
	rift64_profile_parse(file, &profile);
	fclose(file);
	assert(profile.countPerOp == 2 && profile.saveType == RIFT64_EEPROM_16K);

	const Rift64GameEntry game = {0, 0, RIFT64_SAVE_FLASHRAM, 4};
	const Rift64GameProfile defaults = {3, RIFT64_SAVE_SRAM};
	Rift64GameProfile effective = rift64_profile_resolve(profile, &game, defaults);
	assert(effective.countPerOp == 2 && effective.saveType == RIFT64_EEPROM_16K);

	profile.countPerOp = 0;
	effective = rift64_profile_resolve(profile, &game, defaults);
	assert(effective.countPerOp == 4 && effective.saveType == RIFT64_EEPROM_16K);

	profile.saveType = 0;
	effective = rift64_profile_resolve(profile, &game, defaults);
	assert(effective.countPerOp == 4 && effective.saveType == RIFT64_SAVE_FLASHRAM);

	effective = rift64_profile_resolve(profile, NULL, defaults);
	assert(effective.countPerOp == 3 && effective.saveType == RIFT64_SAVE_SRAM);
	const Rift64GameEntry timingOnly = {0, 0, 0, 1};
	effective = rift64_profile_resolve(profile, &timingOnly, defaults);
	assert(effective.countPerOp == 1 && effective.saveType == RIFT64_SAVE_SRAM);
	const Rift64GameEntry* mario = rift64_gamedb_find(0xa03cf036, 0xbcc1c5d2);
	assert(mario && mario->saveType == RIFT64_EEPROM_4K);
	puts("Game profile parsing and precedence passed");
}

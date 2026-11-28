// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef RIFT64_GAME_PROFILE_H
#define RIFT64_GAME_PROFILE_H

#include <stdbool.h>
#include <stdio.h>
#include "rift64_gamedb.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
	unsigned char countPerOp;
	unsigned char saveType;
} Rift64GameProfile;

extern char defaultSaveType;

void rift64_profile_parse(FILE* input, Rift64GameProfile* profile);
Rift64GameProfile rift64_profile_resolve(Rift64GameProfile profile,
                                        const Rift64GameEntry* game,
                                        Rift64GameProfile defaults);
void rift64_profile_set_usb(bool usb);
const char* rift64_profile_root(void);
void rift64_profile_load(unsigned int crc1, unsigned int crc2, Rift64GameProfile* profile);
bool rift64_profile_save(unsigned int crc1, unsigned int crc2, Rift64GameProfile profile);
const char* rift64_save_type_name(unsigned int type);

#ifdef __cplusplus
}
#endif

#endif

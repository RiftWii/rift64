// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

enum { CHEAT_LIMIT = 10 };
void cheats_load(unsigned crc1, unsigned crc2);
int cheats_list(const char** labels);
int cheats_toggle(int index);
void cheats_apply(void);

#ifdef __cplusplus
}
#endif

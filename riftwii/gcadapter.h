// SPDX-FileCopyrightText: 2026 RiftWii contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef RIFT64_GCADAPTER_H
#define RIFT64_GCADAPTER_H

#include <stdbool.h>

#include "gcad/rtgcad.h"

#ifdef __cplusplus
extern "C" {
#endif

void gcadapter_start(void);
// Returns whether the set of connected adapter ports changed this frame.
bool gcadapter_poll(void);
bool gcadapter_read(unsigned port, gcad_pad* pad);
void gcadapter_rumble(unsigned port, bool enabled);
void gcadapter_stop(void);

#ifdef __cplusplus
}
#endif

#endif

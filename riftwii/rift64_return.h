// SPDX-FileCopyrightText: 2026 RiftWii contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Rift64's way back to RiftWii, behind the main menu's "Return to RiftWii"
// button.
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// Whether RiftWii can be started from here: its boot.dol on the SD card or
// a USB drive, or its channel installed.
int rift64_riftwii_found(void);

// Stops input and releases storage and USB before exit or a handoff.
void rift64_prepare_exit(void);

// Starts RiftWii: its boot.dol directly when found (the IOS and hardware
// access RiftWii started this emulator with are kept), otherwise the
// RiftWii channel. Returns only when neither could be started.
void rift64_return_to_riftwii(void);

#ifdef __cplusplus
}
#endif

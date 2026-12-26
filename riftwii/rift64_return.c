// SPDX-FileCopyrightText: 2026 RiftWii contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Going back to RiftWii. A normal exit follows whatever return stub the
// loader left, which may lead to the Homebrew Channel or the Wii Menu; the
// "Return to RiftWii" button always goes to RiftWii instead:
//  1. RiftWii's boot.dol on the SD card or a USB drive, started directly
//     with RiftWii's own DOL starter (dolboot.c), so the IOS and hardware
//     access RiftWii started this emulator with are kept.
//  2. Otherwise the RiftWii channel (title UFTW), which starts the same
//     boot.dol after reloading its IOS.
#include "rift64_return.h"

#include <fat.h>
#include <gccore.h>
#include <ogc/usb.h>
#include <ogc/usbstorage.h>
#include <sdcard/wiisd_io.h>
#include <stdio.h>
#include <string.h>

#include "../fileBrowser/fileBrowser.h"
#include "../fileBrowser/fileBrowser-libfat.h"
#include "../gc_memory/MEM2.h"
#include "../main/ROM-Cache.h"
#include "dolboot.h"
#include "gcadapter.h"

#define RIFTWII_CHANNEL 0x0001000155465457ULL  // 00010001 "UFTW"

// Rift64 mounts the SD card as "sd" and a USB drive as "fat" for its own
// files. RiftWii is looked for there first, then on drives mounted here
// under names of their own when the emulator hadn't mounted them.
typedef struct {
    const char* path;       // as Rift64 reads it
    const char* argv0;      // as RiftWii is told it was started from
    const char* own_mount;  // the name used when mounting it here
    DISC_INTERFACE* device;  // fatMountSimple takes it non-const
} RiftWiiPlace;

static const RiftWiiPlace places[] = {
    {"sd:/apps/riftwii/boot.dol", "sd:/apps/riftwii/boot.dol", "r64sd", &__io_wiisd},
    {"fat:/apps/riftwii/boot.dol", "usb:/apps/riftwii/boot.dol", "r64usb", &__io_usbstorage},
};

static int file_exists(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}

// The place's path as it can be opened now: Rift64's own mount, or one made
// here. Empty when RiftWii's boot.dol isn't on that drive.
static void openable_path(const RiftWiiPlace* place, char* out, size_t out_size) {
    out[0] = 0;
    if (file_exists(place->path)) {
        snprintf(out, out_size, "%s", place->path);
        return;
    }
    char own_path[64];
    snprintf(own_path, sizeof(own_path), "%s:/apps/riftwii/boot.dol", place->own_mount);
    if (!file_exists(own_path)) {
        // Mounting fails quietly when the card or drive isn't there.
        fatMountSimple(place->own_mount, place->device);
    }
    if (file_exists(own_path)) snprintf(out, out_size, "%s", own_path);
}

static int channel_installed(void) {
    u32 tmd_size = 0;
    return ES_GetStoredTMDSize(RIFTWII_CHANNEL, &tmd_size) >= 0 && tmd_size > 0;
}

int rift64_riftwii_found(void) {
    char path[64];
    for (unsigned i = 0; i < sizeof(places) / sizeof(places[0]); ++i) {
        openable_path(&places[i], path, sizeof(path));
        if (path[0]) return 1;
    }
    return channel_installed();
}

// Emulation has stopped and the ROM cache is closed before any read.
// Staging here leaves MEM1 available even when the recompiler filled its heap.
static void* stage_dol(u32 size) {
    if (size > ROMCACHE_SIZE) return NULL;
    DCFlushRange(ROMCACHE_LO, (size + 31) & ~31u);
    return ROMCACHE_LO;
}
static void release_staging(void* data) { (void)data; }

// Everything written so far (saves, settings) reaches the cards before
// another program takes over.
static void unmount_all(void) {
    fatUnmount("sd:");
    fatUnmount("fat:");
    for (unsigned i = 0; i < sizeof(places) / sizeof(places[0]); ++i) {
        char mount[16];
        snprintf(mount, sizeof(mount), "%s:", places[i].own_mount);
        fatUnmount(mount);
    }
}

void rift64_prepare_exit(void) {
    static bool prepared;
    if (prepared) return;
    prepared = true;

    gcadapter_stop();
    ROMCache_deinit();
    pauseRemovalThread();
    unmount_all();
    USBStorage_Deinitialize();
    // The DOL handoff keeps IOS. Close libogc's HID host and its pending
    // list request after storage is done, so RiftWii can initialize USB.
    USB_Deinitialize();
}

void rift64_return_to_riftwii(void) {
    ROMCache_deinit();
    char path[64];
    for (unsigned i = 0; i < sizeof(places) / sizeof(places[0]); ++i) {
        openable_path(&places[i], path, sizeof(path));
        if (!path[0]) continue;
        u32 size = 0;
        u8* dol = dolboot_read(path, &size, stage_dol, release_staging);
        // A DOL that doesn't fit, or whose far copy finds no room in what
        // the emulator left of MEM2, is not started here; the channel is
        // tried next.
        if (!dol || !dolboot_valid(dol, size)) continue;
        rift64_prepare_exit();
        dolboot_run(dol, places[i].argv0);
    }
    if (channel_installed()) {
        rift64_prepare_exit();
        WII_Initialize();
        WII_LaunchTitle(RIFTWII_CHANNEL);
    }
}

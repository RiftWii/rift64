// SPDX-FileCopyrightText: 2026 RiftWii contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstring>
#include "../main/rift64_game_profile.h"

extern "C" {
#include "../gc_input/controller.h"
#include "../fileBrowser/fileBrowser.h"
#include "../fileBrowser/fileBrowser-libfat.h"
}

extern void writeConfig(FILE* f);

namespace config {

inline bool onUsb()
{
	return strncmp(rift64_profile_root(), "fat:", 4) == 0;
}

// Write one complete file before replacing the previous settings. Each
// controller type has its own file containing all four of its slots.
inline bool save(bool usb, controller_t* controller = nullptr)
{
	if (!fileBrowser_libfat_init(usb ? &saveDir_libfat : &saveDir_libfat_Default))
		return false;
	const char* root = usb ? "fat:/rift64" : "sd:/rift64";
	char path[48], temporary[56];
	if (controller)
		snprintf(path, sizeof(path), "%s/control%c.cfg", root, controller->identifier);
	else
		snprintf(path, sizeof(path), "%s/settings.cfg", root);
	snprintf(temporary, sizeof(temporary), "%s.tmp", path);
	FILE* file = fopen(temporary, "wb");
	if (!file) return false;
	if (controller)
		save_configurations(file, controller);
	else
		writeConfig(file);
	const bool complete = !ferror(file);
	if (fclose(file) == 0 && complete && fileBrowser_libfat_replaceSave(path, temporary))
		return true;
	remove(temporary);
	return false;
}

} // namespace config

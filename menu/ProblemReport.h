// SPDX-FileCopyrightText: 2026 RiftWii contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace report {

enum Event : unsigned
{
	Boot, Load, LoadFailed, Play, Pause, StartFailed, ReadFailed,
	SaveLoaded, AutoSaved, SaveFailed, StateFailed, Remapped, SettingsChanged
};

void log(Event event, int value = 0);
void startSession();

} // namespace report

void showProblemReport();

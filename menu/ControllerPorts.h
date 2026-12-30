// SPDX-FileCopyrightText: 2026 RiftWii contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "../rift64_compat.h"
#include "../main/wii64config.h"
extern "C" {
#include "../gc_input/controller.h"
}

namespace ports {
const char* const players[] = { "Player 1", "Player 2", "Player 3", "Player 4" };

inline const char* controllerName(char id)
{
	switch (id)
	{
	case 'G': return "GameCube";
	case 'C': return "Classic Controller";
	case 'P': return "Wii U Pro";
	case 'N': return "Wii Remote + Nunchuk";
	case 'W': return "Wii Remote";
	case 'D': return "Extenmote GC";
	case 'U': return "Extenmote N64";
	case 'S': return "Extenmote SNES";
	case 'F': return "Extenmote NES";
	default: return "Controller";
	}
}

// Use the same device order as automatic assignment. A Wii Remote and
// its extension occupy one port, including on the remapping screen.
inline controller_t* wiiController(int port)
{
#ifdef HW_RVL
	for (controller_t* type : controller_ts)
		if (type != &controller_GC && type->available[port]) return type;
	return &controller_Wiimote;
#else
	return nullptr;
#endif
}

inline void refresh()
{
	if (padAutoAssign)
	{
		auto_assign_controllers();
		return;
	}
	for (controller_t* type : controller_ts) type->refreshAvailable();
	for (int i = 0; i < 4; ++i)
	{
		const int port = padAssign[i];
		if (padType[i] == PADTYPE_GAMECUBE)
			assign_controller(i, &controller_GC, port);
		else if (padType[i] == PADTYPE_WII)
			assign_controller(i, wiiController(port), port);
		else
			unassign_controller(i);
	}
}

} // namespace ports

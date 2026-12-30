// SPDX-FileCopyrightText: 2026 RiftWii contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef MENU_SKIN_H
#define MENU_SKIN_H

#include "GraphicsGX.h"

namespace menu {
namespace skin {

const GXColor Ink = {20, 39, 70, 255};
const GXColor MutedInk = {77, 96, 121, 255};
const GXColor AccentInk = {20, 82, 165, 255};
const GXColor BlueTop = {32, 109, 213, 255};
const GXColor BlueBottom = {19, 75, 170, 255};
const GXColor Navy = {16, 37, 72, 255};
const GXColor Sky = {115, 213, 255, 255};
const GXColor White = {255, 255, 255, 255};
const GXColor Edge = {181, 198, 219, 255};
const GXColor PlayerInk[] = {
	{23, 87, 161, 255}, {171, 49, 52, 255}, {27, 111, 67, 255}, {131, 87, 13, 255},
};

inline void card(Graphics& gfx, float x, float y, float width, float height,
                 bool focused, bool selected, bool active)
{
	// The player can always spot the cursor, even on a selected option.
	const GXColor shadow = {30, 54, 96, 42};
	const GXColor chosen = {213, 234, 255, 255};
	const GXColor disabled = {222, 230, 239, 255};
	const GXColor edge = focused ? Navy : (selected ? AccentInk : Edge);
	const GXColor fill = !active ? disabled : (selected ? chosen : White);
	gfx.fillRoundedRect(x, y + 2, width, height, 7, shadow, shadow);
	gfx.fillRoundedRect(x, y, width, height, 7, edge, edge);
	gfx.fillRoundedRect(x + 1, y + 1, width - 2, height - 2, 6,
	                    focused ? BlueTop : fill, focused ? BlueBottom : fill);
	if (selected)
	{
		const GXColor mark = focused ? Sky : AccentInk;
		gfx.fillRoundedRect(x + width / 4, y + height - 4, width / 2, 3, 1, mark, mark);
	}
}

inline void dimContent(Graphics& gfx)
{
	gfx.setColor((GXColor){7, 20, 44, 164});
	// The projection clips the scrim to the screen in 4:3.
	gfx.fillRect(-104, 68, 848, 362);
}

inline void panel(Graphics& gfx, float x, float y, float width, float height, u8 alpha = 255)
{
	const GXColor edge = {159, 175, 196, alpha};
	const GXColor top = {255, 255, 255, alpha};
	const GXColor bottom = {236, 242, 248, alpha};
	const GXColor shadow = {66, 86, 113, u8(alpha / 3)};
	gfx.fillRoundedRect(x, y + 4, width, height, 11, shadow, shadow);
	gfx.fillRoundedRect(x, y, width, height, 11, edge, edge);
	gfx.fillRoundedRect(x + 1, y + 1, width - 2, height - 2, 10, top, bottom);
}

} // namespace skin
} // namespace menu

#endif

// SPDX-FileCopyrightText: 2026 RiftWii contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef MENU_SKIN_H
#define MENU_SKIN_H

#include "GraphicsGX.h"

namespace menu {
namespace skin {

const GXColor Ink = {35, 43, 56, 255};
const GXColor MutedInk = {86, 99, 115, 255};
const GXColor AccentInk = {14, 100, 136, 255};
const GXColor BlueTop = {76, 143, 224, 255};
const GXColor BlueBottom = {44, 99, 176, 255};
const GXColor White = {255, 255, 255, 255};
const GXColor Edge = {171, 184, 201, 255};
const GXColor PlayerInk[] = {
	{23, 87, 161, 255}, {171, 49, 52, 255}, {27, 111, 67, 255}, {131, 87, 13, 255},
};

inline void card(Graphics& gfx, float x, float y, float width, float height,
                 bool focused, bool selected, bool active)
{
	const GXColor shadow = {96, 118, 146, 64};
	const GXColor lightBottom = {228, 234, 242, 255};
	const GXColor disabledTop = {237, 241, 246, 255};
	const GXColor disabledBottom = {223, 230, 238, 255};
	const float inset = focused ? 2.0f : 1.0f;

	gfx.fillRoundedRect(x, y + 2, width, height, 10, shadow, shadow);
	gfx.fillRoundedRect(x, y, width, height, 10, focused ? BlueTop : Edge,
	                    focused ? BlueBottom : Edge);
	if (focused && selected)
	{
		const GXColor halo = {194, 227, 255, 255};
		gfx.fillRoundedRect(x + 1, y + 1, width - 2, height - 2, 9, halo, halo);
		gfx.fillRoundedRect(x + 3, y + 3, width - 6, height - 6, 7, BlueTop, BlueBottom);
		return;
	}
	const GXColor top = selected ? BlueTop : (active ? White : disabledTop);
	const GXColor bottom = selected ? BlueBottom : (active ? lightBottom : disabledBottom);
	gfx.fillRoundedRect(x + inset, y + inset, width - 2 * inset, height - 2 * inset,
	                    10 - inset, top, bottom);
}

inline void dimContent(Graphics& gfx)
{
	gfx.setColor((GXColor){57, 76, 102, 112});
	// The projection clips the scrim to the screen in 4:3.
	gfx.fillRect(-104, 68, 848, 362);
}

inline void panel(Graphics& gfx, float x, float y, float width, float height, u8 alpha = 255)
{
	const GXColor edge = {159, 175, 196, alpha};
	const GXColor top = {255, 255, 255, alpha};
	const GXColor bottom = {236, 242, 248, alpha};
	const GXColor shadow = {66, 86, 113, u8(alpha / 3)};
	gfx.fillRoundedRect(x, y + 4, width, height, 16, shadow, shadow);
	gfx.fillRoundedRect(x, y, width, height, 16, edge, edge);
	gfx.fillRoundedRect(x + 1, y + 1, width - 2, height - 2, 15, top, bottom);
}

} // namespace skin
} // namespace menu

#endif

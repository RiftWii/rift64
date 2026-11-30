// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef N64CONTROLLERPHOTO_H
#define N64CONTROLLERPHOTO_H

#include "../libgui/Image.h"
#include "../libgui/MenuSkin.h"

extern "C" unsigned char ControlN64PhotoTexture[];

inline void drawN64ControllerPhoto(menu::Graphics& gfx, int x, int y, int width, int height)
{
	// Nintendo-64-Controller-Gray-Flat.jpg, Evan-Amos, public domain.
	// https://commons.wikimedia.org/wiki/File:Nintendo-64-Controller-Gray-Flat.jpg
	static menu::Image photo(ControlN64PhotoTexture, 192, 188, GX_TF_RGB5A3,
	                         GX_CLAMP, GX_CLAMP, GX_FALSE);
	gfx.setTEV(GX_MODULATE);
	gfx.enableBlending(true);
	gfx.setColor(menu::skin::White);
	photo.activateImage(GX_TEXMAP0);
	gfx.drawImage(0, x, y, width, height, 0, 1, 0, 1);
}

#endif

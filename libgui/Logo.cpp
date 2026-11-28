/**
 * Rift64 - Logo.cpp
 * Copyright (C) 2009 sepp256
 * Copyright (C) 2026 RiftWii contributors
 *
 * The menu's 3D logo: Rift64's "R", six flat pieces extruded into blocks,
 * swinging gently so it stays readable. The camera, placement and stick
 * control follow Wii64's logo; its letter models are gone.
 *
 * This program is free software; you can redistribute it and/
 * or modify it under the terms of the GNU General Public Li-
 * cence as published by the Free Software Foundation; either
 * version 2 of the Licence, or any later version.
 *
 * This program is distributed in the hope that it will be use-
 * ful, but WITHOUT ANY WARRANTY; without even the implied war-
 * ranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public Licence for more details.
 *
**/

#include "Logo.h"
#include "GraphicsGX.h"
#include <math.h>

namespace menu {

namespace {

// One piece of the letter: a convex outline (counter-clockwise, in letter
// units, y up) that is extruded LETTER_DEPTH deep.
struct Piece { float x[4], y[4]; };

// The "R", 30 wide and 40 high: the stem, the top bar, its bevelled
// corner, the bowl's right side, the middle bar (bevelled into the bowl)
// and the leg.
const Piece LETTER_R[] = {
	{{ 0,  8,  8,  0}, { 0,  0, 40, 40}},	// stem
	{{ 8, 23, 23,  8}, {32, 32, 40, 40}},	// top bar
	{{23, 30, 30, 23}, {32, 32, 34, 40}},	// top corner
	{{22, 30, 30, 22}, {24, 24, 32, 32}},	// bowl
	{{ 8, 23, 30,  8}, {18, 18, 24, 24}},	// middle bar
	{{22, 30, 22, 14}, { 0,  0, 18, 18}},	// leg
};
const float LETTER_WIDTH = 30, LETTER_HEIGHT = 40, LETTER_DEPTH = 10;

// RiftWii's blue: the front lit, the sides and back in shade.
const GXColor FRONT_COLOR = {0x4a, 0x8c, 0xf0, 0xff};
const GXColor SIDE_COLOR = {0x2a, 0x5c, 0xb8, 0xff};
const GXColor BACK_COLOR = {0x1c, 0x3c, 0x80, 0xff};

void vertex(float px, float py, float pz, GXColor color)
{
	GX_Position3f32(px, py, pz);
	GX_Color4u8(color.r, color.g, color.b, color.a);
}

// The letter is centred on the origin, so it swings around its middle.
// The menu's view has y growing downward, so the outline is flipped.
void drawPiece(const Piece& piece)
{
	const float front = LETTER_DEPTH / 2, back = -LETTER_DEPTH / 2;
	float px[4], py[4];
	for (int i = 0; i < 4; i++)
	{
		px[i] = piece.x[i] - LETTER_WIDTH / 2;
		py[i] = LETTER_HEIGHT / 2 - piece.y[i];
	}
	for (int i = 0; i < 4; i++)
		vertex(px[i], py[i], front, FRONT_COLOR);
	for (int i = 3; i >= 0; i--)
		vertex(px[i], py[i], back, BACK_COLOR);
	for (int i = 0; i < 4; i++)
	{
		const int next = (i + 1) % 4;
		vertex(px[i], py[i], back, SIDE_COLOR);
		vertex(px[next], py[next], back, SIDE_COLOR);
		vertex(px[next], py[next], front, SIDE_COLOR);
		vertex(px[i], py[i], front, SIDE_COLOR);
	}
}

} // namespace

Logo::Logo()
		: logoMode(LOGO_R),
		  x(0),
		  y(0),
		  z(0),
		  size(1.4f),  // the "R" alone is narrower than Wii64's letters were
		  rotateAuto(0),
		  rotateX(0),
		  rotateY(0)
{
	setVisible(false);
}

Logo::~Logo()
{
}

void Logo::setLocation(float newX, float newY, float newZ)
{
	x = newX;
	y = newY;
	z = newZ;
}

void Logo::setSize(float newSize)
{
	size = newSize;
}

void Logo::setMode(int mode)
{
	logoMode = mode;
}

void Logo::updateTime(float deltaTime)
{
	//Overload in Component class
}

void Logo::drawComponent(Graphics& gfx)
{
	Mtx v, m, mv, tmp;
	guVector cam = {0.0F, 0.0F, 0.0F},
		up = {0.0F, 1.0F, 0.0F},
		look = {0.0F, 0.0F, -1.0F},
		axisX = {1.0F, 0.0F, 0.0F},
		axisY = {0.0F, 1.0F, 0.0F};

	guLookAt(v, &cam, &up, &look);
	rotateAuto += 1;

	// The GameCube pad's C stick still turns the logo, as in Wii64.
	rotateX += PAD_SubStickX(0) / 32;
	rotateY += PAD_SubStickY(0) / 32;

	if (!isVisible())
		return;

	const float swing = 30.0f * sinf(rotateAuto * (float)M_PI / 240.0f);
	guMtxIdentity(m);
	guMtxRotAxisDeg(tmp, &axisX, -10 - rotateY);
	guMtxConcat(m, tmp, m);
	guMtxRotAxisDeg(tmp, &axisY, swing - rotateX);
	guMtxConcat(m, tmp, m);
	guMtxScale(tmp, size, size, size);
	guMtxConcat(m, tmp, m);
	guMtxTransApply(m, m, x, y, z);
	guMtxConcat(v, m, mv);
	GX_LoadPosMtxImm(mv, GX_PNMTX0);

	// Both faces of every quad are drawn; the depth test sorts them.
	GX_SetCullMode(GX_CULL_NONE);
	GX_SetZMode(GX_ENABLE, GX_GEQUAL, GX_TRUE);

	GX_ClearVtxDesc();
	GX_SetVtxDesc(GX_VA_PNMTXIDX, GX_PNMTX0);
	GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
	GX_SetVtxDesc(GX_VA_CLR0, GX_DIRECT);
	GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
	GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);

	GX_SetNumChans(1);
	GX_SetNumTexGens(0);
	GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORDNULL, GX_TEXMAP_NULL, GX_COLOR0A0);
	GX_SetTevOp(GX_TEVSTAGE0, GX_PASSCLR);

	const int pieces = sizeof(LETTER_R) / sizeof(LETTER_R[0]);
	const int quadsPerPiece = 6;
	GX_Begin(GX_QUADS, GX_VTXFMT0, pieces * quadsPerPiece * 4);
	for (int i = 0; i < pieces; i++)
		drawPiece(LETTER_R[i]);
	GX_End();

	gfx.drawInit();
}

} //namespace menu

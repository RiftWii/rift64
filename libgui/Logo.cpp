/**
 * Rift64 - Logo.cpp
 * Copyright (C) 2009 sepp256
 * Copyright (C) 2026 RiftWii contributors
 *
 * The menu's 3D logo: Rift64's emblem, the "R" split by its rift, swinging
 * gently so it stays readable. Its triangles are made by
 * tools/make_logo_model.py (LogoModel.h). The camera, placement and stick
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
#include "LogoModel.h"

namespace menu {

namespace {

void vertex(const LogoVertex& v)
{
	GX_Position3f32(v.x, v.y, v.z);
	GX_Color4u8(v.r, v.g, v.b, 0xff);
}

} // namespace

Logo::Logo()
		: logoMode(LOGO_R),
		  x(0),
		  y(0),
		  z(0),
		  size(1.4f),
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

	// Faces turned away are culled, and the sides are drawn before the
	// front, so the letter covers its own sides without a depth test (the
	// menu's 2D drawing compares with GX_ALWAYS, so depth sorts nothing).
	GX_SetCullMode(GX_CULL_BACK);
	GX_SetZMode(GX_DISABLE, GX_ALWAYS, GX_FALSE);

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

	// Rift64's emblem: the sides striped navy, yellow and green, then the
	// back and the front (blue body, red curve and leg, the white rift).
	const int quadVertices = sizeof(LOGO_QUADS) / sizeof(LOGO_QUADS[0]);
	GX_Begin(GX_QUADS, GX_VTXFMT0, quadVertices);
	for (int i = 0; i < quadVertices; i++)
		vertex(LOGO_QUADS[i]);
	GX_End();
	const int triangleVertices = sizeof(LOGO_TRIANGLES) / sizeof(LOGO_TRIANGLES[0]);
	GX_Begin(GX_TRIANGLES, GX_VTXFMT0, triangleVertices);
	for (int i = 0; i < triangleVertices; i++)
		vertex(LOGO_TRIANGLES[i]);
	GX_End();
	GX_SetCullMode(GX_CULL_NONE);

	gfx.drawInit();
}

} //namespace menu

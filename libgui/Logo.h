/**
 * Rift64 - Logo.h
 * Copyright (C) 2009 sepp256
 * Copyright (C) 2026 RiftWii contributors
 *
 * The menu's 3D logo: Rift64's "R" (it replaces Wii64's letter models,
 * whose name and logo Rift64 doesn't use).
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

#ifndef LOGO_H
#define LOGO_H

#include "Component.h"

namespace menu {

class Logo : public Component
{
public:
	Logo();
	~Logo();
	void setLocation(float x, float y, float z);
	void setSize(float size);
	void setMode(int mode);
	void updateTime(float deltaTime);
	void drawComponent(Graphics& gfx);
	enum LogoMode
	{
		LOGO_R=0
	};

private:
	int logoMode;
	float x, y, z, size;
	float rotateAuto, rotateX, rotateY;

};

} //namespace menu

#endif

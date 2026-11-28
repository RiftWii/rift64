// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef MODERN_F3D_H
#define MODERN_F3D_H

#include "Types.h"

struct SPVertex;

enum ModernF3DFlags
{
	ModernBranchW = 1,
	ModernBetaB = 2,
	ModernNoOcclusion = 4,
	ModernLegacyVertices = 8,
	ModernProfiling = 16
};

bool DetectF3DEX3(const char* data, u32 length, u8& flags);
void ModernF3D_Init(u32 type, u8 flags);
void ModernF3D_ProcessVertex(SPVertex& vertex);
bool ModernF3D_IsTriangle(u32 opcode);

#endif

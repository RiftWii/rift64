// SPDX-License-Identifier: GPL-2.0-or-later
// Run with: c++ -fpermissive -Wno-int-to-pointer-cast -D__LINUX__ -std=c++11 tools/tests/modern_f3d.cpp glN64_GX/ModernF3D.cpp -o modern-f3d-test

#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#include "../../glN64_GX/RSP.h"
#include "../../glN64_GX/ModernF3D.h"

gSPInfo gSP;
gDPInfo gDP;
RSPInfo RSP;
GBIInfo GBI;
static MicrocodeInfo microcode;
static u8 ram[4096];
u8* RDRAM = ram;
u32 RDRAMSize = sizeof(ram);
u32 G_VTX = 1, G_BRANCH_Z = 4, G_TRI1 = 5, G_TRI2 = 6, G_QUAD = 7;
u32 G_DL = 0xde, G_MOVEWORD = 0xdb, G_MOVEMEM = 0xdc, G_MTX = 0xda, G_MTX_LOAD = 2;
static std::vector<u32> triangles;
static bool listPushed;

static void StoreByte(u32 address, u8 value) { ram[address ^ 3] = value; }

static void StoreWord(u32 address, u32 word)
{
	for (u32 i = 0; i < 4; ++i)
		StoreByte(address + i, word >> (24 - 8 * i));
}

static u32 FetchWord(u32 address)
{
	u32 value = 0;
	for (u32 i = 0; i < 4; ++i)
		value = (value << 8) | ram[(address + i) ^ 3];
	return value;
}

// Replace the shared rendering and command endpoints for a headless dispatch test.
static void HalfWord(u32, u32 value) { gDP.half_1 = value; }
static void Geometry(u32 w0, u32 w1) { gSP.geometryMode = (gSP.geometryMode & (w0 & 0xffffff)) | w1; }
static void StandardListCommand(u32 w0, u32 target)
{
	if (w0 & 0x10000)
		gSPBranchList(target);
	else
		gSPDisplayList(target);
}
void F3DEX2_MoveWord(u32 w0, u32 w1);
void F3DEX2_Init()
{
	GBI.cmd[0xe1] = HalfWord;
	GBI.cmd[0xd9] = Geometry;
	GBI.cmd[0xdb] = F3DEX2_MoveWord;
	GBI.cmd[G_DL] = StandardListCommand;
}
void F3DEX2_Mtx(u32, u32) {}
void F3DEX2_MoveMem(u32, u32) {}
void F3DEX2_MoveWord(u32 w0, u32 w1)
{
	if (((w0 >> 16) & 255) == G_MW_FOG)
	{
		gSP.fog.multiplier = w1 >> 16;
		gSP.fog.offset = w1;
	}
	else if (((w0 >> 16) & 255) == G_MW_NUMLIGHT)
		gSP.numLights = w1 / 24;
}
void gSPDisplayList(u32 target)
{
	gSPBranchList(target);
	listPushed = true;
}
void gSPBranchList(u32 target) { RSP.PC[RSP.PCi] = RSP_SegmentToPhysical(target); }
void gSPSegment(s32 index, s32 address) { gSP.segment[index] = address; }
void gSPPerspNormalize(u16) {}
void gSPNumLights(s32 count) { gSP.numLights = count; }
void gSPFlushTriangles() {}
void OGL_ClearDepthBuffer() {}
void gSPProcessVertex(u32 vertex) { ModernF3D_ProcessVertex(gSP.vertices[vertex]); }
void gSPTriangle(s32 a, s32 b, s32 c) { triangles.push_back((a << 16) | (b << 8) | c); }
void gSPLightColor(u32 index, u32 color)
{
	gSP.lights[index - 1].r = ((color >> 24) & 255) / 256.0f;
	gSP.lights[index - 1].g = ((color >> 16) & 255) / 256.0f;
	gSP.lights[index - 1].b = ((color >> 8) & 255) / 256.0f;
}

static void Run(const u32* words, u32 count, u32 expectedEnd)
{
	for (u32 i = 0; i < count; ++i)
		StoreWord(i * 4, words[i]);
	RSP.PC[0] = 0;
	for (u32 commands = 0; RSP.PC[0] < count * 4 && commands < count; ++commands)
	{
		const u32 pc = RSP.PC[0];
		const u32 w0 = FetchWord(pc);
		const u32 w1 = FetchWord(pc + 4);
		RSP.PC[0] += 8;
		assert(GBI.cmd[w0 >> 24]);
		GBI.cmd[w0 >> 24](w0, w1);
	}
	assert(RSP.PC[0] == expectedEnd);
}

static u32 MoveLight(u32 offset, u32 size)
{
	return 0xdc00000a | ((size / 8 - 1) << 19) | ((offset / 8) << 8);
}

static void SelectMicrocode(u32 type, u8 flags)
{
	microcode.type = type;
	microcode.modernFlags = flags;
	GBI.current = &microcode;
	ModernF3D_Init(type, flags);
}

int main()
{
	char identifier[400] = {};
	std::strcpy(identifier + 0x138, "F3DEX3_BrW_NOC_B");
	u8 flags = 0;
	assert(!DetectF3DEX3(identifier, 0x138, flags));
	assert(DetectF3DEX3(identifier, sizeof(identifier), flags));
	assert(flags == (ModernBranchW | ModernNoOcclusion | ModernBetaB));

	for (int i = 0; i < 4; ++i)
		gSP.matrix.modelView[0][i][i] = gSP.matrix.combined[i][i] = 1;

	SelectMicrocode(F3DEX3, flags);
	StoreWord(0x200, 0x00000000);
	StoreWord(0x204, 0x00007800);
	StoreWord(0x208, 0x0040ffc0);
	StoreWord(0x20c, 0x80a040ff);
	StoreWord(0x220, 0xff000001);
	StoreWord(0x228, 0x00100000);
	const u32 commands[] = {
		0xd9000000, G_LIGHTING | G_ZBUFFER | 0x800 | 0x80,
		0xdb020000, 16,
		MoveLight(0x10, 16), 0x220,
		0xdb008010, 32,
		0xdb080000, 0x0080ff80,
		0x01001002, 0x200,
		0xe1000000, 0xaabb,
		0xd5000010, 0x260,
		0x0b060004, 0x200,
		0x08040201, 0x87000000,
	};
	Run(commands, sizeof(commands) / sizeof(*commands), sizeof(commands));
	const SPVertex& vertex = gSP.vertices[0];
	assert(std::fabs(vertex.r - 0.498f) < 0.01f);
	assert(vertex.s == 3 && vertex.t == -2 && vertex.w == 1);
	assert(gSP.segment[1] == 0x200 && gSP.numLights == 1);
	assert(gSP.fog.multiplier == 128 && gSP.fog.offset == -128);
	assert(FetchWord(0x260) == 0xaabbaabb && FetchWord(0x26c) == 0xaabbaabb);
	assert(triangles.size() == 2 && triangles[0] == 0x0102 && triangles[1] == 0x030100);

	// A nonzero DMA hint changes the RSP fetch size, leaving the target at 0x240.
	const u32 hintedCall[] = {0xde000098, 0x01000040};
	Run(hintedCall, 2, 0x240);
	assert(listPushed);

	listPushed = false;
	const u32 hintedBranch[] = {0xde010098, 0x01000040};
	Run(hintedBranch, 2, 0x240);
	assert(!listPushed);

	const u32 branch[] = {0xe1000000, 0x40, 0x04000000, 2};
	Run(branch, sizeof(branch) / sizeof(*branch), 0x40);

	triangles.clear();
	SelectMicrocode(F3DEX3, 0);
	const u32 strips[] = {0x08000204, 0x06fefefe, 0x09000204, 0x06fefefe};
	Run(strips, sizeof(strips) / sizeof(*strips), sizeof(strips));
	assert(triangles.size() == 4 && triangles[1] == 0x020103 && triangles[3] == 0x000203);

	SelectMicrocode(F3DZEX, ModernBranchW);
	StoreWord(0x20c, 0x7f0000ff);
	const u32 zelda[] = {0xd9000000, G_LIGHTING | G_ZBUFFER | 0x400000,
	                     0xdb020000, 24, MoveLight(48, 16), 0x220,
	                     0x01001002, 0x200, 0x05000204, 0};
	Run(zelda, sizeof(zelda) / sizeof(*zelda), sizeof(zelda));
	assert(gSP.vertices[0].r > 0.99f && gSP.vertices[0].g == 0);
	Run(branch, sizeof(branch) / sizeof(*branch), 0x40);
	std::puts("Modern F3D display lists passed");
}

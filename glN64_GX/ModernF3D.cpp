// SPDX-License-Identifier: GPL-2.0-or-later

#ifdef __GX__
#include <gccore.h>
#endif

#include <math.h>
#include <string.h>
#include "GBI.h"
#include "F3DEX2.h"
#include "RSP.h"
#include "ModernF3D.h"
#include "3DMath.h"
#include "PairedLoads.h"

void F3DEX2_Init();
void F3DEX2_Mtx(u32 w0, u32 w1);
void F3DEX2_MoveMem(u32 w0, u32 w1);
void F3DEX2_MoveWord(u32 w0, u32 w1);
void OGL_ClearDepthBuffer();

// Command layout follows HackerN64/F3DEX3's GBI and GLideN64's F3DZEX2/F3DEX3 dispatch.
static const u32 PackedNormals = 0x800;
static const u32 LightToAlpha = 0x1000;
static const u32 Specular = 0x2000;
static const u32 FresnelColor = 0x4000;
static const u32 FresnelAlpha = 0x8000;
static const u32 PointLighting = 0x400000;
static u8 commandFlags;
static bool dex3;
static f32 viewportZScale, viewportZOffset;

static bool IdentifierEquals(const char* name, const char* expected, u32 length)
{
	for (u32 i = 0; i < length; ++i)
	{
		char c = name[i];
		if (c >= 'a' && c <= 'z')
			c -= 'a' - 'A';
		if (c != expected[i])
			return false;
	}
	return true;
}

bool DetectF3DEX3(const char* data, u32 length, u8& flags)
{
	const u32 bannerOffset = 0x138;
	if (length < bannerOffset + 8 ||
	    !IdentifierEquals(data + bannerOffset, "F3DEX3", 6))
		return false;

	u32 cursor = bannerOffset + 6;
	if (data[cursor] != '_' && data[cursor] != ' ')
		return false;

	flags = 0;
	while (cursor < length && data[cursor] == '_')
	{
		const u32 start = ++cursor;
		while (cursor < length && data[cursor] > ' ' && data[cursor] != '_')
			++cursor;
		const u32 size = cursor - start;
		if (size == 3 && IdentifierEquals(data + start, "BRW", size))
			flags |= ModernBranchW;
		else if (size == 3 && IdentifierEquals(data + start, "NOC", size))
			flags |= ModernNoOcclusion;
		else if (size == 3 && IdentifierEquals(data + start, "LVP", size))
			flags |= ModernLegacyVertices;
		else if (size == 1 && IdentifierEquals(data + start, "B", size))
			flags |= ModernBetaB;
		else if (size == 2 && (IdentifierEquals(data + start, "PA", size) ||
		                       IdentifierEquals(data + start, "PB", size) ||
		                       IdentifierEquals(data + start, "PC", size)))
			flags |= ModernProfiling;
	}
	return true;
}

static bool RdramContains(u32 address, u32 length)
{
	return address <= RDRAMSize && length <= RDRAMSize - address;
}

static u8 ReadByte(u32 address)
{
#ifndef _BIG_ENDIAN
	address ^= 3;
#endif
	return RDRAM[address];
}

static s16 ReadShort(u32 address)
{
	return (s16)((ReadByte(address) << 8) | ReadByte(address + 1));
}

static void WriteByte(u32 address, u8 value)
{
#ifndef _BIG_ENDIAN
	address ^= 3;
#endif
	RDRAM[address] = value;
}

static f32 Clamp(f32 value, f32 low, f32 high)
{
	return value < low ? low : value > high ? high : value;
}

static f32 Dot(const f32* a, const f32* b)
{
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

// 1 / sqrt(x) for x > 0. The Wii's CPU has no square root instruction, and
// sqrtf plus a division per axis cost hundreds of cycles on every lit
// vertex. frsqrte gives about 12 bits; two Newton steps give full float
// precision, far beyond the 8 bits a lit color keeps.
static f32 ReciprocalSqrt(f32 x)
{
#if defined(__GX__) && defined(_ARCH_PPC)
	double estimate;
	__asm__("frsqrte %0, %1" : "=f"(estimate) : "f"((double)x));
	f32 r = (f32)estimate;
	r = r * (1.5f - 0.5f * x * r * r);
	r = r * (1.5f - 0.5f * x * r * r);
	return r;
#else
	return 1.0f / sqrtf(x);
#endif
}

static void NormalizeNonzero(f32* vector)
{
	const f32 lengthSquared = Dot(vector, vector);
	if (lengthSquared > 0)
	{
		const f32 scale = ReciprocalSqrt(lengthSquared);
		for (int i = 0; i < 3; ++i)
			vector[i] *= scale;
	}
}

static void ReadDirection(u32 address, f32* direction)
{
	for (int i = 0; i < 3; ++i)
		direction[i] = (s8)ReadByte(address + i);
	NormalizeNonzero(direction);
}

static void LoadLight(u32 address, u32 index, u32 size)
{
	const u32 slots = dex3 ? 10 : 8;
	if (index >= slots || size < 8)
		return;

	const u32 color = ((u32)ReadByte(address) << 24) | (ReadByte(address + 1) << 16) |
	                  (ReadByte(address + 2) << 8);
	gSPLightColor(index + 1, color);
	memset(gSP.lights[index].attenuation, 0, sizeof(gSP.lights[index].attenuation));
	gSP.lights[index].specularSize = 0;
	if (size < 16)
		return;

	f32 direction[3];
	ReadDirection(address + 8, direction);
	gSP.lights[index].x = direction[0];
	gSP.lights[index].y = direction[1];
	gSP.lights[index].z = direction[2];
	for (int axis = 0; axis < 3; ++axis)
		gSP.lights[index].position[axis] = ReadShort(address + 8 + axis * 2);
	gSP.lights[index].attenuation[0] = ReadByte(address + 3);
	gSP.lights[index].attenuation[1] = ReadByte(address + 7);
	gSP.lights[index].attenuation[2] = ReadByte(address + 14);
	gSP.lights[index].specularSize = ReadByte(address + 15);
}

static void MoveMem(u32 w0, u32 w1)
{
	const u32 target = w0 & 0xff;
	if (target != G_MV_LIGHT)
	{
		if (!dex3 || target == F3DEX2_MV_VIEWPORT)
			F3DEX2_MoveMem(w0, w1);
		const u32 address = RSP_SegmentToPhysical(w1);
		if (dex3 && target == F3DEX2_MV_VIEWPORT && RdramContains(address, 16))
		{
			viewportZScale = ReadShort(address + 4);
			viewportZOffset = ReadShort(address + 12);
			gSP.viewport.vscale[1] = fabsf(gSP.viewport.vscale[1]);
			gSPCullBoundsGeneration++;
			gSP.viewport.y = gSP.viewport.vtrans[1] - gSP.viewport.vscale[1];
			gSP.viewport.height = 2 * gSP.viewport.vscale[1];
			gSP.viewport.nearz = (viewportZOffset - viewportZScale) / 32768;
			gSP.viewport.farz = (viewportZOffset + viewportZScale) / 32768;
		}
		return;
	}

	const u32 offset = ((w0 >> 8) & 0xff) * 8;
	const u32 size = (((w0 >> 19) & 31) + 1) * 8;
	const u32 address = RSP_SegmentToPhysical(w1);
	if (!RdramContains(address, size))
		return;

	if (!dex3)
	{
		if (offset < 48 && offset % 24 == 0 && size >= 12)
		{
			const u32 index = offset / 24;
			ReadDirection(address + 8, gSP.modern.lookAt[index]);
			gSP.modern.lookAtLoaded[index] = true;
		}
		else if (offset >= 48 && offset % 24 == 0)
			LoadLight(address, (offset - 48) / 24, size);
		return;
	}

	for (u32 cursor = 0; cursor < size; cursor += 8)
	{
		const u32 destination = offset + cursor;
		const u32 source = address + cursor;
		if (destination == 0)
		{
			for (int axis = 0; axis < 3; ++axis)
				gSP.modern.camera[axis] = ReadShort(source + axis * 2);
		}
		else if (destination == 8)
		{
			for (int axis = 0; axis < 2; ++axis)
			{
				ReadDirection(source + axis * 4, gSP.modern.lookAt[axis]);
				gSP.modern.lookAtLoaded[axis] = true;
			}
		}
		else if (destination >= 0x10 && destination <= 0xa0 && destination % 16 == 0)
			LoadLight(source, (destination - 0x10) / 16, size - cursor);
		else if (destination == 0xa8 && size - cursor >= 24 &&
		         !(commandFlags & ModernNoOcclusion))
		{
			for (int i = 0; i < 12; ++i)
				gSP.modern.plane[i] = ReadShort(source + i * 2);
			gSP.modern.planeLoaded = true;
		}
	}
}

static void MoveEffect(u32 offset, u16 value)
{
	if (offset == 6)
		gSPPerspNormalize(value);
	else if (offset < sizeof(gSP.modern.effects) && offset % 2 == 0)
		gSP.modern.effects[offset / 2] = value;
}

static void MoveWord(u32 w0, u32 w1)
{
	const u32 target = (w0 >> 16) & 0xff;
	const u32 offset = w0 & 0xffff;
	switch (target)
	{
		case G_MW_MATRIX:
			if (offset & 0x8000)
				MoveEffect(offset & 0x7fff, w1);
			else
			{
				MoveEffect(offset, w1 >> 16);
				MoveEffect(offset + 2, w1);
			}
			break;
		case G_MW_NUMLIGHT:
			if (w1 <= 9 * 16)
				gSPNumLights(w1 / 16);
			break;
		case G_MW_LIGHTCOL:
			if ((offset & 15) == 0 || (offset & 15) == 4)
				gSPLightColor(offset / 16 + 1, w1);
			break;
		case G_MW_SEGMENT:
		case G_MW_FOG:
			F3DEX2_MoveWord(w0, w1);
			break;
	}
}

static u32 VertexLimit()
{
	if (!dex3)
		return 32;
	// Star Road Classic's Beta B lists load through slot 58. Rejecting
	// the whole batch would leave stale vertices even below slot 56.
	return (commandFlags & ModernBetaB) ? 64 : 56;
}

static bool CanDeferLighting(u32 mode);

static void LoadVertices(u32 w0, u32 w1)
{
	const u32 count = (w0 >> 12) & 0xff;
	const u32 end = (w0 >> 1) & 0x7f;
	const u32 limit = VertexLimit();
	const u32 address = RSP_SegmentToPhysical(w1);
	if (count > end || end > limit || !RdramContains(address, count * 16))
		return;

	// Bytes 12 to 14 are a color, or a normal when lighting is on. Converting
	// integers to floats is slow on the Wii's CPU, so convert only what this
	// mode uses: lit vertices replace their color unless F3DEX3 multiplies it
	// in (packed normals) or keeps it (light to alpha).
	const u32 mode = gSP.geometryMode;
	const bool lit = (mode & G_LIGHTING) != 0;
	const bool packedNormals = dex3 && (mode & PackedNormals);
	const bool needColor = !lit || (dex3 && (mode & (PackedNormals | LightToAlpha)));
	const bool defer = CanDeferLighting(mode);
	const u8 slot = defer ? gSPModernShadingSlot(commandFlags, dex3) : 0;
	for (u32 index = end - count, source = address; index < end; ++index, source += 16)
	{
		SPVertex& vertex = gSP.vertices[index];
#if defined(__GX__) && defined(_BIG_ENDIAN)
		if ((address & 7) == 0)
		{
			// Same values as below, two at a time (see PairedLoads.h).
			const u8* bytes = &RDRAM[source];
			LoadPairS16(bytes, &vertex.x);                  // x, y
			LoadSingleS16WithOne(bytes + 4, &vertex.z);     // z, and w = 1 (the transform sets w)
			vertex.flag = *(const s16*)(bytes + 6);
			LoadPairS16Scaled(bytes + 8, &vertex.s, 1.0f / 32.0f);
			if (needColor)
			{
				LoadPairU8(bytes + 12, &vertex.r);           // r, g
				LoadPairU8(bytes + 14, &vertex.b);           // b, a
			}
			else
				LoadSingleU8(bytes + 15, &vertex.a);
			if (lit && !packedNormals)
			{
				LoadPairS8Scaled(bytes + 12, &vertex.nx, 1.0f / 128.0f);
				LoadSingleS8Scaled(bytes + 14, &vertex.nz, 1.0f / 128.0f);
			}
			else if (lit)
			{
				const u16 packed = vertex.flag;
				vertex.nx = (s16)(packed & 0xf800) / 2048.0f / 16.0f;
				vertex.ny = (s16)((packed << 5) & 0xfc00) / 1024.0f / 32.0f;
				vertex.nz = (s16)(packed << 11) / 2048.0f / 16.0f;
			}
			if (defer)
				gSPProcessModernVertexDeferred(index, slot);
			else
				gSPProcessVertex(index);
			continue;
		}
#endif
#ifdef _BIG_ENDIAN
		// RDRAM is kept in the N64's byte order here: read halfwords directly.
		const s16* half = (const s16*)&RDRAM[source];
		const u8* byte = &RDRAM[source];
		vertex.x = half[0];
		vertex.y = half[1];
		vertex.z = half[2];
		vertex.flag = half[3];
		vertex.s = half[4] * (1.0f / 32.0f);
		vertex.t = half[5] * (1.0f / 32.0f);
		const u8 byte12 = byte[12], byte13 = byte[13], byte14 = byte[14];
		vertex.a = GXcastu8f32(byte[15]);
#else
		vertex.x = ReadShort(source);
		vertex.y = ReadShort(source + 2);
		vertex.z = ReadShort(source + 4);
		vertex.flag = ReadShort(source + 6);
		vertex.s = ReadShort(source + 8) / 32.0f;
		vertex.t = ReadShort(source + 10) / 32.0f;
		const u8 byte12 = ReadByte(source + 12), byte13 = ReadByte(source + 13), byte14 = ReadByte(source + 14);
		vertex.a = GXcastu8f32(ReadByte(source + 15));
#endif
		if (needColor)
		{
			vertex.r = GXcastu8f32(byte12);
			vertex.g = GXcastu8f32(byte13);
			vertex.b = GXcastu8f32(byte14);
		}
		if (lit)
		{
			if (packedNormals)
			{
				const u16 packed = vertex.flag;
				vertex.nx = (s16)(packed & 0xf800) / 2048.0f / 16.0f;
				vertex.ny = (s16)((packed << 5) & 0xfc00) / 1024.0f / 32.0f;
				vertex.nz = (s16)(packed << 11) / 2048.0f / 16.0f;
			}
			else
			{
				vertex.nx = (s8)byte12 * (1.0f / 128.0f);
				vertex.ny = (s8)byte13 * (1.0f / 128.0f);
				vertex.nz = (s8)byte14 * (1.0f / 128.0f);
			}
		}
		if (defer)
			gSPProcessModernVertexDeferred(index, slot);
		else
			gSPProcessVertex(index);
	}
}

static bool Occluded(const SPVertex& v)
{
	if (!gSP.modern.planeLoaded || v.w <= 0 ||
	    fabsf(v.x) >= v.w || fabsf(v.y) >= v.w || fabsf(v.z) >= v.w)
		return false;

	// Use float screen coordinates and only reject triangles wholly inside the plane.
	// GX clips boundary triangles normally and resolves their visibility with its Z buffer.
	const s16* c = gSP.modern.plane;
	const f32 x = 4 * (v.x / v.w * gSP.viewport.vscale[0] + gSP.viewport.vtrans[0]);
	const f32 y = 4 * (-v.y / v.w * gSP.viewport.vscale[1] + gSP.viewport.vtrans[1]);
	const f32 screen[4] = {x, y, x, y};
	const f32 edges[4] = {-y, -x, y, x};
	for (int i = 0; i < 4; ++i)
		if (4 * screen[i] * c[i] / 32768.0f + edges[i] / 2 >= c[i + 4] / 2.0f)
			return false;

	const f32 depth = Clamp(v.x * c[8], -32768, 32767) +
	                  Clamp(v.y * c[9], -32768, 32767) +
	                  Clamp(v.z * c[10], -32768, 32767);
	return depth >= c[11];
}

// The inputs lighting reads. Rift64 passes them in so a vertex can be lit
// later with the state saved when it was loaded (gSP.cpp, deferred lighting).
struct LightInputs
{
	u32 mode;
	bool dex3;
	u8 commandFlags;
	const u16* effects;
	s32 numLights;
	const SPLightEntry* lights;
	const f32* camera;
};

static void LightVertex(SPVertex& v, const f32* world, const f32* normal, const LightInputs& in)
{
	const u32 mode = in.mode;
	const bool ao = in.dex3 && (mode & ((in.commandFlags & ModernBetaB) ? 0x100 : 0x40));
	const f32 alphaOffset = v.a - 1.0f;
	const f32 ambient = ao ? 1.0f + alphaOffset * in.effects[0] / 65536.0f : 1.0f;
	const int count = in.numLights;
	f32 rgb[3] = {in.lights[count].r * ambient, in.lights[count].g * ambient,
	              in.lights[count].b * ambient};
	f32 reflected[3] = {normal[0], normal[1], normal[2]};
	f32 facing = 0;
	if (in.dex3 && (mode & (Specular | FresnelColor | FresnelAlpha)))
	{
		f32 view[3];
		for (int axis = 0; axis < 3; ++axis)
			view[axis] = in.camera[axis] - world[axis];
		NormalizeNonzero(view);
		facing = Dot(view, normal);
		if (mode & Specular)
			for (int axis = 0; axis < 3; ++axis)
				reflected[axis] = 2 * facing * normal[axis] - view[axis];
	}

	for (int i = 0; i < count; ++i)
	{
		const f32* coeff = in.lights[i].attenuation;
		const bool point = coeff[0] != 0 && (in.dex3 || (mode & PointLighting));
		f32 direction[3] = {in.lights[i].x, in.lights[i].y, in.lights[i].z};
		f32 attenuation = 1;
		if (point)
		{
			for (int axis = 0; axis < 3; ++axis)
				direction[axis] = in.lights[i].position[axis] - world[axis];

			// F3DZEX uses the original doubled Z term. F3DEX3 fixes the distance calculation.
			const f32 length = sqrtf(Dot(direction, direction) +
			                         (in.dex3 ? 0 : direction[2] * direction[2]));
			if (length > 0)
				for (int axis = 0; axis < 3; ++axis)
					direction[axis] = Clamp(direction[axis] * (in.dex3 ? 1 : 4) / length, -1, 1);
			const f32 distance = floorf(length);
			attenuation += ((in.dex3 ? coeff[0] : 0) + 2 * distance * coeff[1] +
			                distance * distance * coeff[2] / 8) / 65536.0f;
		}

		f32 intensity = Clamp(Dot(reflected, direction), 0, 1);
		if (in.dex3 && (mode & Specular))
			intensity = Clamp(1.0f - (1.0f - intensity) * in.lights[i].specularSize, 0, 1);
		if (ao)
			intensity *= 1.0f + alphaOffset * in.effects[point ? 2 : 1] / 65536.0f;
		if (point)
			intensity /= attenuation;
		rgb[0] += in.lights[i].r * intensity;
		rgb[1] += in.lights[i].g * intensity;
		rgb[2] += in.lights[i].b * intensity;
	}

	if (in.dex3 && (mode & LightToAlpha))
		v.a *= Clamp((rgb[0] + rgb[1] + rgb[2]) / 3.0f, 0, 1);
	else
	{
		const bool packed = in.dex3 && (mode & PackedNormals);
		v.r = Clamp(rgb[0], 0, 1) * (packed ? v.r : 1);
		v.g = Clamp(rgb[1], 0, 1) * (packed ? v.g : 1);
		v.b = Clamp(rgb[2], 0, 1) * (packed ? v.b : 1);
	}
	if (in.dex3 && (mode & (FresnelColor | FresnelAlpha)))
	{
		const f32 fresnel = Clamp(facing * (s16)in.effects[6] / 32768.0f +
		                          (s16)in.effects[7] / 32768.0f, 0, 1);
		if (mode & FresnelColor)
			v.r = v.g = v.b = fresnel;
		if (mode & FresnelAlpha)
			v.a = fresnel;
	}
}

static LightInputs CurrentLightInputs()
{
	LightInputs in;
	in.mode = gSP.geometryMode;
	in.dex3 = dex3;
	in.commandFlags = commandFlags;
	in.effects = gSP.modern.effects;
	in.numLights = gSP.numLights;
	in.lights = gSP.lights;
	in.camera = gSP.modern.camera;
	return in;
}

static void TransformNormal(const SPVertex& v, const f32 (*model)[4], f32* normal)
{
	const f32 inputNormal[3] = {v.nx, v.ny, v.nz};
	normal[0] = normal[1] = normal[2] = 0;
	for (int axis = 0; axis < 3; ++axis)
		for (int i = 0; i < 3; ++i)
			normal[axis] += inputNormal[i] * model[i][axis];
	NormalizeNonzero(normal);
}

// The effects after lighting that only move texture coordinates or depth.
static void ApplyVertexOffsets(SPVertex& v, u32 mode)
{
	if (dex3 && (mode & ((commandFlags & ModernBetaB) ? 0x80 : 0x100)))
	{
		v.s += (s16)gSP.modern.effects[8] / 32.0f;
		v.t += (s16)gSP.modern.effects[9] / 32.0f;
	}
	if (dex3 && !(commandFlags & ModernBetaB) && (mode & 0x80))
		v.z += (s16)gSP.modern.effects[10] * v.w / 32768.0f;
	// GX applies linear fog at submission, matching F3DEX3's draw-time fog state.
	// It also samples F3DZEX fog at submission when the list changes fog after loading vertices.
}

void ModernF3D_ProcessVertex(SPVertex& v)
{
	const f32 position[3] = {v.x, v.y, v.z};
	const f32 (*model)[4] = gSP.matrix.modelView[gSP.matrix.modelViewi];
	TransformVertex(&v.x, gSP.matrix.combined);
	v.occluded = dex3 && Occluded(v);

	const u32 mode = gSP.geometryMode;
	if (mode & G_LIGHTING)
	{
		f32 world[3] = {}, normal[3];
		TransformNormal(v, model, normal);
		// The world position only feeds point lights and the view vector of
		// specular and Fresnel shading; skip its 12 multiply-adds otherwise.
		bool needWorld = dex3 && (mode & (Specular | FresnelColor | FresnelAlpha));
		for (int i = 0; i < gSP.numLights && !needWorld; ++i)
			needWorld = gSP.lights[i].attenuation[0] != 0 && (dex3 || (mode & PointLighting));
		if (needWorld)
		{
			for (int axis = 0; axis < 3; ++axis)
			{
				world[axis] = model[3][axis];
				for (int i = 0; i < 3; ++i)
					world[axis] += position[i] * model[i][axis];
			}
		}
		LightVertex(v, world, normal, CurrentLightInputs());
		if (mode & G_TEXTURE_GEN)
		{
			f32 s = gSP.modern.lookAtLoaded[0] ? Dot(normal, gSP.modern.lookAt[0]) : normal[0];
			f32 t = gSP.modern.lookAtLoaded[1] ? Dot(normal, gSP.modern.lookAt[1]) : normal[1];
			v.s = (mode & G_TEXTURE_GEN_LINEAR) ? acosf(Clamp(s, -1, 1)) * 325.94931f : (s + 1) * 512;
			v.t = (mode & G_TEXTURE_GEN_LINEAR) ? acosf(Clamp(t, -1, 1)) * 325.94931f : (t + 1) * 512;
		}
	}
	ApplyVertexOffsets(v, mode);
}

// Rift64: lighting can wait for a drawn triangle only when it writes nothing
// but the colour and needs no world position: no texture generation, no
// specular, Fresnel or light-to-alpha (they change alpha, which triangle
// alpha culling reads, or need the camera), and no point lights.
static bool CanDeferLighting(u32 mode)
{
	if (!(mode & G_LIGHTING) || (mode & G_TEXTURE_GEN))
		return false;
	if (dex3 && (mode & (Specular | FresnelColor | FresnelAlpha | LightToAlpha)))
		return false;
	for (int i = 0; i < gSP.numLights; ++i)
		if (gSP.lights[i].attenuation[0] != 0 && (dex3 || (mode & PointLighting)))
			return false;
	return true;
}

void ModernF3D_ProcessVertexPosition(SPVertex& v)
{
	TransformVertex(&v.x, gSP.matrix.combined);
	v.occluded = dex3 && Occluded(v);
	ApplyVertexOffsets(v, gSP.geometryMode);
}

void ModernF3D_LightDeferred(SPVertex& v, u32 mode, bool savedDex3, u8 savedFlags, const u16* effects,
                             s32 numLights, const SPLightEntry* lights, f32 (*model)[4])
{
	LightInputs in;
	in.mode = mode;
	in.dex3 = savedDex3;
	in.commandFlags = savedFlags;
	in.effects = effects;
	in.numLights = numLights;
	in.lights = lights;
	in.camera = gSP.modern.camera; // unused: deferred lighting has no specular or Fresnel
	const f32 world[3] = {0, 0, 0}; // unused: and no point lights
	f32 normal[3];
	TransformNormal(v, model, normal);
	LightVertex(v, world, normal, in);
}


static void Branch(u32 w0, u32 w1)
{
	const u32 index = (w0 >> 1) & 127;
	if (index >= VertexLimit())
		return;

	const SPVertex& v = gSP.vertices[index];
	f32 depth = truncf(v.w);
	if (!(commandFlags & ModernBranchW))
	{
		if (v.w == 0)
			return;
		depth = (v.z / v.w * viewportZScale + viewportZOffset) * 65536;
	}
	if (depth < (s32)w1)
		gSPBranchList(gDP.half_1);
}

static void Triangle(u32 a, u32 b, u32 c)
{
	const u32 limit = VertexLimit();
	if (a >= limit || b >= limit || c >= limit)
		return;

	if (dex3)
	{
		const u16 alphaCull = gSP.modern.effects[(commandFlags & ModernBetaB) ? 10 : 11];
		const s8 mode = alphaCull >> 8;
		const u8 threshold = alphaCull;
		const f32 alphaA = gSP.vertices[a].a * 256;
		const f32 alphaB = gSP.vertices[b].a * 256;
		const f32 alphaC = gSP.vertices[c].a * 256;
		if (mode == 1 && alphaA < threshold && alphaB < threshold && alphaC < threshold)
			return;
		if (mode == -1 && alphaA >= threshold && alphaB >= threshold && alphaC >= threshold)
			return;
	}
	gSPTriangle(a, b, c);
}

static void PackedTriangle(u32 word)
{
	Triangle((word >> 17) & 127, (word >> 9) & 127, (word >> 1) & 127);
}

static void Tri1(u32 w0, u32)
{
	PackedTriangle(w0);
	gSPFlushTriangles();
}

static void Tri2(u32 w0, u32 w1)
{
	PackedTriangle(w0);
	PackedTriangle(w1);
	gSPFlushTriangles();
}

static void StripOrFan(u32 w0, u32 w1)
{
	const u32 vertex[7] = {(w0 >> 17) & 127, (w0 >> 9) & 127, (w0 >> 1) & 127,
	                       (w1 >> 25) & 127, (w1 >> 17) & 127, (w1 >> 9) & 127, (w1 >> 1) & 127};
	const bool fan = (w0 >> 24) == 0x09;
	for (int i = 2; i < 7 && vertex[i] < 64; ++i)
	{
		if (fan)
			Triangle(vertex[0], vertex[i - 1], vertex[i]);
		else if (i % 2)
			Triangle(vertex[i - 1], vertex[i - 2], vertex[i]);
		else
			Triangle(vertex[i - 2], vertex[i - 1], vertex[i]);
	}
	gSPFlushTriangles();
}

static void Snake(u32 w0, u32)
{
	u8 a = w0;
	u8 b = w0 >> 8;
	u8 c = w0 >> 16;
	if (!(a & 1))
		return;

	u32 cursor = RSP.PC[RSP.PCi] - 4;
	for (;;)
	{
		Triangle((a >> 1) & 63, b >> 1, c >> 1);
		if ((a & 0x80) || !RdramContains(cursor, 1))
			break;
		const u8 next = ReadByte(cursor++);
		if (next & 1)
			c = a;
		else
			b = a;
		a = next;
	}
	RSP.PC[RSP.PCi] = (cursor + 7) & ~7u;
	RSP.nextCmd = RdramContains(RSP.PC[RSP.PCi], 8) ? ReadByte(RSP.PC[RSP.PCi]) : 0;
	gSPFlushTriangles();
}

static void RelSegment(u32 w0, u32 w1)
{
	gSPSegment((w0 >> 2) & 15, RSP_SegmentToPhysical(w1));
}

static void Memset(u32 w0, u32 w1)
{
	const u32 address = RSP_SegmentToPhysical(w1);
	const u32 length = w0 & 0xfffff0;
	if (!length || !RdramContains(address, length))
		return;

	const u16 value = gDP.half_1;
	for (u32 i = 0; i < length; i += 2)
	{
		WriteByte(address + i, value >> 8);
		WriteByte(address + i + 1, value);
	}
	// GX keeps depth outside guest RAM. Mirror a conventional full Z clear.
	if (address == gDP.depthImageAddress && value == 0xfffc &&
	    length >= gDP.colorImage.width * gDP.colorImage.height * 2 &&
	    gDP.colorImage.height > 0)
		OGL_ClearDepthBuffer();
}

static void Flush(u32, u32)
{
	gSPFlushTriangles();
}

static void LightToRDP(u32 w0, u32 w1)
{
	if (commandFlags & ModernProfiling)
		return;
	const int light = gSP.numLights - (int)((w0 >> 12) & 15);
	if (light < 0 || light >= 10)
		return;
	const u32 opcode = w1 >> 24;
	if (opcode < G_SETFOGCOLOR || opcode > G_SETENVCOLOR)
		return;
	const u32 r = (u32)Clamp(gSP.lights[light].r * 256, 0, 255);
	const u32 g = (u32)Clamp(gSP.lights[light].g * 256, 0, 255);
	const u32 b = (u32)Clamp(gSP.lights[light].b * 256, 0, 255);
	GBI.cmd[opcode](w1, (r << 24) | (g << 16) | (b << 8) | (w0 & 255));
}

static void Matrix(u32 w0, u32 w1)
{
	F3DEX2_Mtx(w0 ^ G_MTX_LOAD, w1);
}

bool ModernF3D_IsTriangle(u32 opcode)
{
	return GBI.current && GBI.current->type == F3DEX3 &&
	       (opcode == 0x08 || (opcode == 0x09 && !(commandFlags & ModernBetaB)));
}

void ModernF3D_Init(u32 type, u8 flags)
{
	dex3 = type == F3DEX3;
	commandFlags = flags;
	viewportZScale = viewportZOffset = 0;
	memset(&gSP.modern, 0, sizeof(gSP.modern));
	memset(gSP.lights, 0, sizeof(gSP.lights));
	gSP.numLights = 0;
	F3DEX2_Init();
	GBI.cmd[G_VTX] = LoadVertices;
	GBI.cmd[G_MOVEMEM] = MoveMem;
	GBI.cmd[G_BRANCH_Z] = Branch;
	GBI.cmd[G_TRI1] = Tri1;
	GBI.cmd[G_TRI2] = Tri2;
	GBI.cmd[G_QUAD] = Tri2;
	if (!dex3)
		return;

	// F3DEX3's G_DL hint changes the RSP DMA batch size. Keep F3DEX2's
	// handler, which starts execution at the original target address.
	GBI.cmd[G_MOVEWORD] = MoveWord;
	GBI.cmd[0x08] = (flags & ModernBetaB) ? Snake : StripOrFan;
	if (!(flags & ModernBetaB))
		GBI.cmd[0x09] = StripOrFan;
	else
		GBI.cmd[G_MTX] = Matrix;
	GBI.cmd[0x0a] = LightToRDP;
	GBI.cmd[0x0b] = RelSegment;
	GBI.cmd[0xd4] = Flush;
	GBI.cmd[0xd5] = Memset;
}

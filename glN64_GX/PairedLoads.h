// SPDX-License-Identifier: GPL-2.0-or-later
// Rift64: converting loads for N64 vertex data.
//
// N64 vertices are 16-bit and 8-bit integers. The C conversions cost five
// instructions and a trip through memory per value, about ten values a
// vertex. Broadway's quantized loads convert two at a time as they load,
// using the GQRs set up in main_gc-menu2.cpp: GQR7 signed 16-bit, GQR4
// signed 8-bit, GQR2 unsigned 8-bit / 256 (the same scale as GXcastu8f32).
// A "single" load fills the second slot with 1.0; a single store writes only
// the first. Sources must be aligned to their element size; callers only
// use these on 8-byte aligned vertices, as the RSP's DMA requires.

#ifndef PAIREDLOADS_H
#define PAIREDLOADS_H

#ifdef __GX__

static inline void LoadPairS16( const void *src, f32 *dst )
{
	__asm__ volatile( "psq_l 0, 0(%0), 0, 7\n\tpsq_st 0, 0(%1), 0, 0"
		: : "b"(src), "b"(dst) : "fr0", "memory" );
}

static inline void LoadSingleS16WithOne( const void *src, f32 *dst )
{
	__asm__ volatile( "psq_l 0, 0(%0), 1, 7\n\tpsq_st 0, 0(%1), 0, 0"
		: : "b"(src), "b"(dst) : "fr0", "memory" );
}

static inline void LoadPairS16Scaled( const void *src, f32 *dst, f32 scale )
{
	__asm__ volatile( "psq_l 0, 0(%0), 0, 7\n\tps_muls0 0, 0, %2\n\tpsq_st 0, 0(%1), 0, 0"
		: : "b"(src), "b"(dst), "f"(scale) : "fr0", "memory" );
}

static inline void LoadPairS8( const void *src, f32 *dst )
{
	__asm__ volatile( "psq_l 0, 0(%0), 0, 4\n\tpsq_st 0, 0(%1), 0, 0"
		: : "b"(src), "b"(dst) : "fr0", "memory" );
}

static inline void LoadSingleS8( const void *src, f32 *dst )
{
	__asm__ volatile( "psq_l 0, 0(%0), 1, 4\n\tpsq_st 0, 0(%1), 1, 0"
		: : "b"(src), "b"(dst) : "fr0", "memory" );
}

static inline void LoadPairS8Scaled( const void *src, f32 *dst, f32 scale )
{
	__asm__ volatile( "psq_l 0, 0(%0), 0, 4\n\tps_muls0 0, 0, %2\n\tpsq_st 0, 0(%1), 0, 0"
		: : "b"(src), "b"(dst), "f"(scale) : "fr0", "memory" );
}

static inline void LoadSingleS8Scaled( const void *src, f32 *dst, f32 scale )
{
	__asm__ volatile( "psq_l 0, 0(%0), 1, 4\n\tps_muls0 0, 0, %2\n\tpsq_st 0, 0(%1), 1, 0"
		: : "b"(src), "b"(dst), "f"(scale) : "fr0", "memory" );
}

static inline void LoadPairU8( const void *src, f32 *dst )
{
	__asm__ volatile( "psq_l 0, 0(%0), 0, 2\n\tpsq_st 0, 0(%1), 0, 0"
		: : "b"(src), "b"(dst) : "fr0", "memory" );
}

static inline void LoadSingleU8( const void *src, f32 *dst )
{
	__asm__ volatile( "psq_l 0, 0(%0), 1, 2\n\tpsq_st 0, 0(%1), 1, 0"
		: : "b"(src), "b"(dst) : "fr0", "memory" );
}

#endif // __GX__

#endif // PAIREDLOADS_H

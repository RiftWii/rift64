/**
 * glN64_GX - CRC.h
 * Copyright (C) 2003 Orkin
 * Copyright (C) 2008, 2009 sepp256 (Port to Wii/Gamecube/PS3)
 *
 * glN64 homepage: http://gln64.emulation64.com
 * Wii64 homepage: http://www.emulatemii.com
 * email address: sepp256@gmail.com
 *
**/

#ifndef __LINUX__
# include <windows.h>
#else
# include "../main/winlnxdefs.h"
#endif // __LINUX__
#define XXH_INLINE_ALL
#define XXH_FORCE_NATIVE_FORMAT 1
#include "../main/xxhash.h"

void CRC_BuildTable();

DWORD CRC_Calculate( DWORD crc, void *buffer, DWORD count );
DWORD CRC_CalculatePalette( DWORD crc, void *buffer, DWORD count );

inline DWORD Hash_Calculate( DWORD hash, void *buffer, DWORD count )
{
	return XXH32(buffer, count, hash);
}

#include <string.h>

// Rift64: texture cache keys. XXH32 spends two multiplies on every four
// bytes, and the Wii's CPU needs several cycles for each, so hashing a
// texture on every switch was the largest single cost in some games.
// This keeps three running values per lane with adds, rotates and xors
// only: a plain sum, a position-weighted sum (each word counts once for
// every word after it) and a rotate-xor chain, two lanes to keep the CPU's
// pipes busy. Telling two different textures apart needs all six to
// match. The six values and the length are folded together with
// MurmurHash3's finalizer at the end, so the result is well mixed.
static inline unsigned int Hash_Rotate( unsigned int value, int bits )
{
	return (value << bits) | (value >> (32 - bits));
}

static inline unsigned int Hash_Finalize( unsigned int hash )
{
	hash ^= hash >> 16;
	hash *= 0x85EBCA6B;
	hash ^= hash >> 13;
	hash *= 0xC2B2AE35;
	hash ^= hash >> 16;
	return hash;
}

static inline unsigned int Hash_LoadWord( const unsigned char *bytes )
{
	unsigned int word;
	memcpy( &word, bytes, sizeof(word) ); // any alignment
	return word;
}

inline DWORD Hash_Fast( DWORD seed, const void *buffer, DWORD count )
{
	const unsigned char *bytes = (const unsigned char*)buffer;
	unsigned int sum0 = seed ^ 0x9E3779B9, weighted0 = 0, chain0 = seed + 0x7F4A7C15;
	unsigned int sum1 = seed ^ 0x6A09E667, weighted1 = 0, chain1 = seed + 0x3C6EF372;

	DWORD offset = 0;
	for (; offset + 8 <= count; offset += 8)
	{
		const unsigned int word0 = Hash_LoadWord( bytes + offset );
		const unsigned int word1 = Hash_LoadWord( bytes + offset + 4 );
		sum0 += word0;
		weighted0 += sum0;
		chain0 = Hash_Rotate( chain0, 5 ) ^ word0;
		sum1 += word1;
		weighted1 += sum1;
		chain1 = Hash_Rotate( chain1, 5 ) ^ word1;
	}

	// Up to seven bytes left: the first four go to lane 0 and the rest to
	// lane 1, in order, so no byte is shifted out. The length is mixed in
	// below, so the zero padding cannot collide with real zeros.
	if (offset < count)
	{
		unsigned int tail0 = 0, tail1 = 0;
		for (DWORD index = 0; offset < count; offset++, index++)
		{
			if (index < 4)
				tail0 = (tail0 << 8) | bytes[offset];
			else
				tail1 = (tail1 << 8) | bytes[offset];
		}
		sum0 += tail0;
		weighted0 += sum0;
		chain0 = Hash_Rotate( chain0, 5 ) ^ tail0;
		sum1 += tail1;
		weighted1 += sum1;
		chain1 = Hash_Rotate( chain1, 5 ) ^ tail1;
	}

	unsigned int hash = Hash_Finalize( seed ^ count );
	hash = Hash_Finalize( hash ^ sum0 );
	hash = Hash_Finalize( hash ^ weighted0 );
	hash = Hash_Finalize( hash ^ chain0 );
	hash = Hash_Finalize( hash ^ sum1 );
	hash = Hash_Finalize( hash ^ weighted1 );
	hash = Hash_Finalize( hash ^ chain1 );
	return hash;
}

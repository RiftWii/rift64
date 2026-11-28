/****************************************************************************
 * GC Zip Extension
 *
 * GC DVD Zip File Loader.
 *
 * The idea here is not to support every zip file on the planet!
 * The unzip routine will simply unzip the first file in the zip archive.
 *
 * For maximum compression, I'd recommend using 7Zip,
 *	7za a -tzip -mx=9 rom.zip rom.smc
 ****************************************************************************/

#include <string.h>
#include <zlib.h>
#include "gczip.h"

static z_stream stream;

int inflate_init(void)
{
	memset(&stream, 0, sizeof(stream));
	return inflateInit2(&stream, -MAX_WBITS);
}

int inflate_chunk(void* dst, unsigned int capacity, void* src, unsigned int length, bool* finished)
{
	stream.avail_in = length;
	stream.next_in = src;
	unsigned char buffer[ZIPCHUNK];
	unsigned int written = 0;

	do
	{
		stream.avail_out = sizeof(buffer);
		stream.next_out = buffer;
		const unsigned int available = stream.avail_in;
		const int result = inflate(&stream, Z_NO_FLUSH);
		if (result != Z_OK && result != Z_STREAM_END && result != Z_BUF_ERROR)
			return -1;

		const unsigned int produced = sizeof(buffer) - stream.avail_out;
		// The ZIP header can understate the size. Check before copying to the ROM cache.
		if (produced > capacity - written)
			return -1;
		if (produced != 0)
			memcpy((unsigned char*)dst + written, buffer, produced);
		written += produced;

		if (result == Z_STREAM_END)
		{
			*finished = true;
			return stream.avail_in == 0 ? (int)written : -1;
		}

		if (produced == 0 && available == stream.avail_in)
			return stream.avail_in == 0 ? (int)written : -1;
	} while (stream.avail_in != 0 || stream.avail_out == 0);

	return written;
}

void inflate_close(void)
{
	inflateEnd(&stream);
}

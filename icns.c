/*
 * Apple icon container (ICNS): a list of pictures, each with a four-letter type
 * and its length, that hold the same icon at several sizes.
 *
 * Three ways to store a picture are read here: a PNG or a JPEG 2000 file as it
 * is, that another filter decodes; run-length coded red, green and blue planes
 * (is32, il32, ih32, it32); and the same with an alpha plane first, after the
 * letters ARGB (ic04, ic05, icsb, icsB). The alpha plane and the separate masks
 * are left out: the output has no transparency.
 */
#include "icns.h"

#include <stdlib.h>
#include <string.h>

/* side of the picture for each type, the largest first; the first one that can be read wins */
static const struct { char type[5]; unsigned short side; } types[] = {
	{"ic10", 1024}, {"ic14", 512}, {"ic09", 512}, {"ic13", 256}, {"ic08", 256}, {"ic07", 128},
	{"it32", 128}, {"ic12", 64}, {"icp6", 64}, {"ih32", 48}, {"SB24", 48}, {"icsB", 36}, {"ic11", 32},
	{"ic05", 32}, {"icp5", 32}, {"il32", 32}, {"sb24", 24}, {"icsb", 18}, {"ic04", 16}, {"icp4", 16}, {"is32", 16}};

static size_t be32(const unsigned char *p)
{
	return ((size_t)p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3];
}

/* One plane of n values, written every third byte of out, or nowhere. Returns what follows it, or NULL. */
static const unsigned char *plane(const unsigned char *p, const unsigned char *end, unsigned char *out, size_t n)
{
	size_t i = 0;
	while (i < n)
	{
		size_t run;
		int same;
		if (p >= end)
			return NULL;
		same = *p & 0x80;
		run = same ? (size_t)*p - 125 : (size_t)*p + 1;
		p++;
		if (run > n - i || (size_t)(end - p) < (same ? 1 : run))
			return NULL;
		for (; run; run--, i++)
		{
			if (out)
				out[i * 3] = *p;
			if (!same)
				p++;
		}
		if (same)
			p++;
	}
	return p;
}

static int pixels(const unsigned char *p, size_t size, const char *type, unsigned side, IcnsPicture *pic)
{
	const unsigned char *end = p + size;
	size_t n = (size_t)side * side, i;
	unsigned c;
	unsigned char *rgb = (unsigned char *)malloc(n * 3);

	if (!rgb)
		return ICNS_ERR_MEMORY;
	if (size >= 4 && !memcmp(p, "ARGB", 4))
	{
		p = plane(p + 4, end, NULL, n);
	}
	else if (size == n * 4)
	{
		/* not compressed: an unused byte, then red, green and blue */
		for (i = 0; i < n; i++)
			memcpy(rgb + i * 3, p + i * 4 + 1, 3);
		goto done;
	}
	else if (!strcmp(type, "it32"))
	{
		p = size >= 4 ? p + 4 : NULL;
	}
	for (c = 0; c < 3 && p; c++)
		p = plane(p, end, rgb + c, n);
	if (!p)
	{
		free(rgb);
		return ICNS_ERR_FORMAT;
	}
done:
	pic->kind = ICNS_PIXELS;
	pic->width = pic->height = side;
	pic->rgb = rgb;
	return ICNS_OK;
}

int icns_read(const unsigned char *data, size_t size, IcnsPicture *pic)
{
	static const unsigned char png[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
	static const unsigned char jp2[8] = {0, 0, 0, 0x0C, 'j', 'P', ' ', ' '};
	static const unsigned char j2k[4] = {0xFF, 0x4F, 0xFF, 0x51};
	size_t t;
	int res = ICNS_ERR_EMPTY;

	memset(pic, 0, sizeof(*pic));
	if (size < 16 || memcmp(data, "icns", 4))
		return ICNS_ERR_FORMAT;
	for (t = 0; t < sizeof(types) / sizeof(types[0]); t++)
	{
		size_t pos = 8;
		while (size - pos >= 8)
		{
			const unsigned char *e = data + pos;
			size_t len = be32(e + 4), n;
			if (len < 8)
				break;
			/* the last picture of a truncated file is tried with what is left of it */
			if (len > size - pos)
				len = size - pos;
			pos += len;
			if (memcmp(e, types[t].type, 4))
				continue;
			n = len - 8;
			e += 8;
			memcpy(pic->type, types[t].type, 5);
			if ((n > 8 && (!memcmp(e, png, 8) || !memcmp(e, jp2, 8))) || (n > 4 && !memcmp(e, j2k, 4)))
			{
				pic->kind = e[0] == 0x89 ? ICNS_PNG : ICNS_JP2;
				pic->file = e;
				pic->file_size = n;
				return ICNS_OK;
			}
			res = pixels(e, n, types[t].type, types[t].side, pic);
			if (res != ICNS_ERR_FORMAT)
				return res;
		}
	}
	return res;
}

/* Apple icon container (ICNS): finds the largest picture of the file. No GPAC here. */
#ifndef ICNS_H
#define ICNS_H
#include <stddef.h>

enum { ICNS_OK = 0, ICNS_ERR_FORMAT, ICNS_ERR_EMPTY, ICNS_ERR_MEMORY };
enum { ICNS_PIXELS, ICNS_PNG, ICNS_JP2 };

typedef struct
{
	int kind;
	char type[5];
	/* ICNS_PIXELS: width * height * 3 bytes, to free() */
	unsigned width, height;
	unsigned char *rgb;
	/* ICNS_PNG, ICNS_JP2: where the file is in the data given */
	const unsigned char *file;
	size_t file_size;
} IcnsPicture;

int icns_read(const unsigned char *data, size_t size, IcnsPicture *pic);
#endif

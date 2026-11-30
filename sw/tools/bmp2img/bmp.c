/*-------------------------------------------------------------------------------
 * bmp2img
 * (c)2026 Anders Granlund
 *-------------------------------------------------------------------------------
 * This file is free software  you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation  either version 2, or (at your option)
 * any later version.
 *
 * This file is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY  without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program  if not, write to the Free Software
 * Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.
 *-----------------------------------------------------------------------------*/

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "bmp.h"

static uint32_t le32(const uint8_t* p)
{
	return  ((uint32_t)p[0] <<  0) | ((uint32_t)p[1] <<  8) |
			((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int32_t le32s(const uint8_t* p)
{
	uint32_t v = le32(p);
	if (v & 0x80000000UL) {
		return -(int32_t)((~v + 1) & 0xFFFFFFFFUL);
	}
	return (int32_t)v;
}

static uint16_t le16(const uint8_t* p)
{
	return ((uint16_t)p[0] << 0) | ((uint16_t)p[1] << 8);
}

int16_t bmp_open(bmp_t* bmp, const char* fname)
{
	uint8_t h[66];
	uint32_t hsize, comp;
	int32_t got;

	memset(bmp, 0, sizeof(bmp_t));
	bmp->fp = fopen(fname, "rb");
	if (bmp->fp == 0) {
		printf("Failed opening '%s'\n", fname);
		return -1;
	}

	/* file header + info header + bitfield masks */
	memset(h, 0, sizeof(h));
	got = (int32_t)fread(h, 1, sizeof(h), bmp->fp);
	if ((got < 54) || (h[0] != 'B') || (h[1] != 'M')) {
		printf("'%s' is not a bmp file\n", fname);
		bmp_close(bmp);
		return -1;
	}

	bmp->offset = (int32_t)le32(&h[10]);
	hsize       = le32(&h[14]);
	bmp->width  = le32s(&h[18]);
	bmp->height = le32s(&h[22]);
	bmp->bpp    = le16(&h[28]);
	comp        = le32(&h[30]);

	if (hsize < 40) {
		printf("Unsupported bmp header\n");
		bmp_close(bmp);
		return -1;
	}
	if (bmp->height < 0) {
		bmp->height = -bmp->height;
		bmp->topdown = 1;
	}
	if ((bmp->width <= 0) || (bmp->height == 0)) {
		printf("Invalid bmp size\n");
		bmp_close(bmp);
		return -1;
	}
	if ((bmp->bpp != 24) && (bmp->bpp != 32)) {
		printf("Unsupported bmp depth: %d bpp\n", bmp->bpp);
		bmp_close(bmp);
		return -1;
	}

	if ((comp == 3) && (bmp->bpp == 32) && (got >= 66) &&
		(le32(&h[54]) == 0x00FF0000UL) &&
		(le32(&h[58]) == 0x0000FF00UL) &&
		(le32(&h[62]) == 0x000000FFUL)) {
		comp = 0;
	}
	if (comp != 0) {
		printf("Unsupported bmp compression\n");
		bmp_close(bmp);
		return -1;
	}

	bmp->stride = ((bmp->width * (bmp->bpp >> 3)) + 3) & ~3L;
	bmp->row = (uint8_t*) malloc(bmp->stride);
	if (bmp->row == 0) {
		printf("Out of memory\n");
		bmp_close(bmp);
		return -1;
	}
	return 0;
}

int16_t bmp_read(bmp_t* bmp, int32_t y, uint8_t* rgb)
{
	uint8_t* src;
	int32_t line, x;
	int16_t step;

	line = bmp->topdown ? y : (bmp->height - 1 - y);
	if (fseek(bmp->fp, bmp->offset + (line * bmp->stride), SEEK_SET) != 0) {
		return -1;
	}
	if ((int32_t)fread(bmp->row, 1, bmp->stride, bmp->fp) != bmp->stride) {
		return -1;
	}

	src = bmp->row;
	step = bmp->bpp >> 3;
	for (x = 0; x < bmp->width; x++) {
		rgb[0] = src[2];
		rgb[1] = src[1];
		rgb[2] = src[0];
		rgb += 3;
		src += step;
	}
	return 0;
}

void bmp_close(bmp_t* bmp)
{
	if (bmp->row) {
		free(bmp->row);
		bmp->row = 0;
	}
	if (bmp->fp) {
		fclose(bmp->fp);
		bmp->fp = 0;
	}
}

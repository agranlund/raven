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
#include "ximg.h"

#define XIMG_PLANES		8
#define XIMG_HDRLEN		(8 + 2 + 1 + (256 * 3))

static uint32_t c2p_lo[256];
static uint32_t c2p_hi[256];

static int16_t put16(FILE* fp, uint16_t v)
{
	putc((v >> 8) & 0xFF, fp);
	return putc(v & 0xFF, fp);
}

static int16_t encode(uint8_t* dst, const uint8_t* src, int16_t n)
{
	uint8_t* start = dst;
	int16_t i, j;

	i = 0;
	while (i < n) {
		if ((src[i] == 0x00) || (src[i] == 0xFF)) {
			j = i + 1;
			while ((j < n) && (src[j] == src[i]) && ((j - i) < 127)) {
				j++;
			}
			*dst++ = (uint8_t)((src[i] & 0x80) | (j - i));
		} else {
			j = i + 1;
			while ((j < n) && ((j - i) < 255)) {
				if (((src[j] == 0x00) || (src[j] == 0xFF)) && (j + 1 < n) && (src[j + 1] == src[j])) {
					break;
				}
				j++;
			}
			*dst++ = 0x80;
			*dst++ = (uint8_t)(j - i);
			memcpy(dst, &src[i], j - i);
			dst += (j - i);
		}
		i = j;
	}
	return (int16_t)(dst - start);
}

int16_t ximg_open(ximg_t* img, const char* fname, int32_t width, int32_t height, int16_t pal[256][3])
{
	int16_t i, p;

	for (i = 0; i < 256; i++) {
		c2p_lo[i] = 0;
		c2p_hi[i] = 0;
		for (p = 0; p < 4; p++) {
			if (i & (1 << p)) {
				c2p_lo[i] |= 1UL << (p * 8);
			}
			if (i & (16 << p)) {
				c2p_hi[i] |= 1UL << (p * 8);
			}
		}
	}

	memset(img, 0, sizeof(ximg_t));
	img->width = width;
	img->height = height;
	img->bpr = (int16_t)((width + 7) >> 3);

	img->planes = (uint8_t*) malloc((int32_t)img->bpr * XIMG_PLANES);
	img->out = (uint8_t*) malloc(((int32_t)img->bpr * 2) + 16);
	if ((img->planes == 0) || (img->out == 0)) {
		printf("Out of memory\n");
		ximg_close(img);
		return -1;
	}

	img->fp = fopen(fname, "wb");
	if (img->fp == 0) {
		printf("Failed creating '%s'\n", fname);
		ximg_close(img);
		return -1;
	}

	put16(img->fp, 1);
	put16(img->fp, XIMG_HDRLEN);
	put16(img->fp, XIMG_PLANES);
	put16(img->fp, 2);
	put16(img->fp, 372);
	put16(img->fp, 372);
	put16(img->fp, (uint16_t)width);
	put16(img->fp, (uint16_t)height);
	fwrite("XIMG", 1, 4, img->fp);
	put16(img->fp, 0);
	for (i = 0; i < 256; i++) {
		put16(img->fp, (uint16_t)pal[i][0]);
		put16(img->fp, (uint16_t)pal[i][1]);
		put16(img->fp, (uint16_t)pal[i][2]);
	}
	if (ferror(img->fp)) {
		printf("Failed writing '%s'\n", fname);
		ximg_close(img);
		return -1;
	}
	return 0;
}

int16_t ximg_write(ximg_t* img, const uint8_t* pix)
{
	uint8_t* dst;
	uint32_t lo, hi;
	int16_t i, k, p, n, bpr;

	bpr = img->bpr;
	for (i = 0; i < bpr; i++) {
		n = (int16_t)(img->width - ((int32_t)i << 3));
		if (n > 8) {
			n = 8;
		}
		lo = 0;
		hi = 0;
		for (k = 0; k < n; k++) {
			lo = (lo << 1) | c2p_lo[*pix];
			hi = (hi << 1) | c2p_hi[*pix];
			pix++;
		}
		lo <<= (8 - n);
		hi <<= (8 - n);
		dst = &img->planes[i];
		*dst = (uint8_t)lo;			dst += bpr;
		*dst = (uint8_t)(lo >> 8);	dst += bpr;
		*dst = (uint8_t)(lo >> 16);	dst += bpr;
		*dst = (uint8_t)(lo >> 24);	dst += bpr;
		*dst = (uint8_t)hi;			dst += bpr;
		*dst = (uint8_t)(hi >> 8);	dst += bpr;
		*dst = (uint8_t)(hi >> 16);	dst += bpr;
		*dst = (uint8_t)(hi >> 24);
	}

	for (p = 0; p < XIMG_PLANES; p++) {
		n = encode(img->out, &img->planes[(int32_t)p * img->bpr], img->bpr);
		if ((int16_t)fwrite(img->out, 1, n, img->fp) != n) {
			return -1;
		}
	}
	return 0;
}

int16_t ximg_close(ximg_t* img)
{
	int16_t ret = 0;
	if (img->fp) {
		if (fclose(img->fp) != 0) {
			ret = -1;
		}
		img->fp = 0;
	}
	if (img->planes) {
		free(img->planes);
		img->planes = 0;
	}
	if (img->out) {
		free(img->out);
		img->out = 0;
	}
	return ret;
}

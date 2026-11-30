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

#include <stdio.h>
#include "dither.h"

#define CUBE_STEP		200
#define CUBE_TOLERANCE	10

static uint8_t qr[64 * 256];
static uint8_t qg[64 * 256];
static uint8_t qb[64 * 256];
static uint8_t cube2pix[216];
static int16_t dsize;
static int16_t dmask;

static int16_t bayer(int16_t x, int16_t y, int16_t size)
{
	int16_t v, bit, d;
	v = 0;
	for (bit = 1; bit < size; bit <<= 1) {
		if (x & bit) {
			d = (y & bit) ? 1 : 2;
		} else {
			d = (y & bit) ? 3 : 0;
		}
		v = (v << 2) + d;
	}
	return v;
}

int16_t dither_init(int16_t pal[256][3], int16_t start, int16_t size, int16_t strength)
{
	uint8_t ok[256];
	int32_t n, lvl, d, dr, dg, db, best;
	int16_t x, y, t, c, i, p, cr, cg, cb, subst;

	/* threshold tables */
	dsize = size;
	dmask = size - 1;
	n = (int32_t)size * size;
	for (y = 0; y < size; y++) {
		for (x = 0; x < size; x++) {
			t = (y * size) + x;

			d = (2L * bayer(x, y, size)) + 1;
			d = (100L * n) + ((d - n) * strength);
			for (c = 0; c < 256; c++) {
				lvl = ((c * 1000L * n) + (d * 255L)) / (51000L * n);
				if (lvl > 5) {
					lvl = 5;
				}
				qr[(t << 8) + c] = (uint8_t)(lvl * 36);
				qg[(t << 8) + c] = (uint8_t)(lvl * 6);
				qb[(t << 8) + c] = (uint8_t)(lvl);
			}
		}
	}

	/* allowed palette indices */
	for (p = 0; p < 256; p++) {
		ok[p] = (uint8_t)((p >= start) && (p < 255));
	}
	ok[0] = 1;
	ok[255] = 1;

	/* nearest allowed palette index for each cube colour */
	subst = 0;
	for (i = 0; i < 216; i++) {
		cr = (i / 36) * CUBE_STEP;
		cg = ((i / 6) % 6) * CUBE_STEP;
		cb = (i % 6) * CUBE_STEP;
		best = 0x7FFFFFFFL;
		for (p = 0; p < 256; p++) {
			if (ok[p]) {
				dr = (int32_t)pal[p][0] - cr;
				dg = (int32_t)pal[p][1] - cg;
				db = (int32_t)pal[p][2] - cb;
				d = (dr * dr) + (dg * dg) + (db * db);
				if (d < best) {
					best = d;
					cube2pix[i] = (uint8_t)p;
				}
			}
		}
		if (best > (3L * CUBE_TOLERANCE * CUBE_TOLERANCE)) {
			subst++;
		}
	}
	return subst;
}

void dither_row(const uint8_t* rgb, uint8_t* pix, int32_t width, int32_t y)
{
	int32_t x;
	int16_t row, t;

	row = (int16_t)(y & dmask) * dsize;
	for (x = 0; x < width; x++) {
		t = (row + ((int16_t)x & dmask)) << 8;
		pix[x] = cube2pix[qr[t + rgb[0]] + qg[t + rgb[1]] + qb[t + rgb[2]]];
		rgb += 3;
	}
}

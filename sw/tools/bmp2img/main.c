/*-------------------------------------------------------------------------------
 * bmp2img
 * (c)2026 Anders Granlund
 *
 * Converting 24/32bit uncompressed bmp to 8-plane ximg usable as
 * desktop background by Thing desktop
 * 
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
#include "pal.h"
#include "ximg.h"
#include "dither.h"

#define PROGRESS_LEN	20L

static int16_t palette[256][3];
static int16_t palette_pix[256][3];
static char fname_buf[256];

static void print_help(void)
{
	printf("usage: bmp2img [options] <in.bmp>\n");
	printf("  -o <file>  output file (default <in>.img)\n");
	printf("  -p <file>  palette file (nvdi.pal or nova_col.inf)\n");
	printf("  -r <n>     first allowed palette index, 16-254 (default 16)\n");
	printf("  -d <n>     dither matrix size 2, 4 or 8 (default 4)\n");
	printf("  -s <n>     dither strength percent, 0-100 (default 100)\n");
}

static const char* outname(const char* fname_in)
{
	char* ext;
	char* p;

	strncpy(fname_buf, fname_in, sizeof(fname_buf) - 5);
	fname_buf[sizeof(fname_buf) - 5] = 0;
	ext = 0;
	for (p = fname_buf; *p; p++) {
		if (*p == '.') {
			ext = p;
		} else if ((*p == '\\') || (*p == '/') || (*p == ':')) {
			ext = 0;
		}
	}
	if (ext == 0) {
		ext = p;
	}
	strcpy(ext, ".img");
	return fname_buf;
}

int main(int argc, char** argv)
{
	bmp_t bmp;
	ximg_t img;
	uint8_t* rgb;
	uint8_t* pix;
	const char* fname_in;
	const char* fname_out;
	const char* fname_pal;
	int32_t y;
	int16_t ret, i, start, size, strength, progress;

	fname_in = 0;
	fname_out = 0;
	fname_pal = 0;
	start = 16;
	size = 4;
	strength = 100;
	for (i = 1; i < argc; i++) {
		if ((strcmp(argv[i], "-o") == 0) && (i + 1 < argc)) {
			fname_out = argv[++i];
		} else if ((strcmp(argv[i], "-p") == 0) && (i + 1 < argc)) {
			fname_pal = argv[++i];
		} else if ((strcmp(argv[i], "-r") == 0) && (i + 1 < argc)) {
			start = atoi(argv[++i]);
		} else if ((strcmp(argv[i], "-d") == 0) && (i + 1 < argc)) {
			size = atoi(argv[++i]);
		} else if ((strcmp(argv[i], "-s") == 0) && (i + 1 < argc)) {
			strength = atoi(argv[++i]);
		} else if (argv[i][0] == '-') {
			print_help();
			return 0;
		} else {
			fname_in = argv[i];
		}
	}
	if ((fname_in == 0) || (start < 16) || (start > 254) ||
		(strength < 0) || (strength > 100) ||
		((size != 2) && (size != 4) && (size != 8))) {
		print_help();
		return 0;
	}

	if (fname_out == 0) {
		fname_out = outname(fname_in);
	}

	memcpy(palette, pal_nvdi, sizeof(palette));
	if (fname_pal) {
		if (pal_load(palette, fname_pal) != 0) {
			return -1;
		}
	}
	pal_pixelorder(palette_pix, palette);
	dither_init(palette_pix, start, size, strength);

	if (bmp_open(&bmp, fname_in) != 0) {
		return -1;
	}
	printf("%s: %ld x %ld, %d bpp\n", fname_in, bmp.width, bmp.height, bmp.bpp);

	ret = -1;
	pix = 0;
	rgb = (uint8_t*) malloc(bmp.width * 3);
	if (rgb) {
		pix = (uint8_t*) malloc(bmp.width);
	}
	if (pix == 0) {
		printf("Out of memory\n");
		goto done;
	}

	if (ximg_open(&img, fname_out, bmp.width, bmp.height, palette_pix) != 0) {
		goto done;
	}

	printf("[");
	for (i = 0; i < PROGRESS_LEN; i++) {
		putchar('.');
	}
    
	printf("]\r[");
	fflush(stdout);
	progress = 0;
	for (y = 0; y < bmp.height; y++) {
		if (bmp_read(&bmp, y, rgb) != 0) {
			printf("\nFailed reading line %ld\n", y);
			ximg_close(&img);
			goto done;
		}
		dither_row(rgb, pix, bmp.width, y);
		if (ximg_write(&img, pix) != 0) {
			printf("\nFailed writing '%s'\n", fname_out);
			ximg_close(&img);
			goto done;
		}
		while (progress < (int16_t)(((y + 1) * PROGRESS_LEN) / bmp.height)) {
			putchar('x');
			fflush(stdout);
			progress++;
		}
	}
	printf("\n");
	if (ximg_close(&img) != 0) {
		printf("Failed writing '%s'\n", fname_out);
		goto done;
	}
	printf("Wrote %s\n", fname_out);
	ret = 0;

done:
	if (pix)
		free(pix);
	if (rgb)
		free(rgb);
	bmp_close(&bmp);
	return ret;
}

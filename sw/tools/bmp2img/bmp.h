#ifndef _BMP_H_
#define _BMP_H_

#include <stdio.h>
#include <stdint.h>

typedef struct {
	FILE*			fp;
	int32_t			width;
	int32_t			height;
	int32_t			stride;
	int32_t			offset;
	int16_t			bpp;
	int16_t			topdown;
	uint8_t*		row;
} bmp_t;

extern int16_t bmp_open(bmp_t* bmp, const char* fname);
extern int16_t bmp_read(bmp_t* bmp, int32_t y, uint8_t* rgb);
extern void bmp_close(bmp_t* bmp);

#endif /* _BMP_H_ */

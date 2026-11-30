#ifndef _XIMG_H_
#define _XIMG_H_

#include <stdio.h>
#include <stdint.h>

typedef struct {
	FILE*			fp;
	int32_t			width;
	int32_t			height;
	int16_t			bpr;
	uint8_t*		planes;
	uint8_t*		out;
} ximg_t;

extern int16_t ximg_open(ximg_t* img, const char* fname, int32_t width, int32_t height, int16_t pal[256][3]);
extern int16_t ximg_write(ximg_t* img, const uint8_t* pix);
extern int16_t ximg_close(ximg_t* img);

#endif /* _XIMG_H_ */

#ifndef _DITHER_H_
#define _DITHER_H_

#include <stdint.h>

extern int16_t dither_init(int16_t pal[256][3], int16_t start, int16_t size, int16_t strength);
extern void dither_row(const uint8_t* rgb, uint8_t* pix, int32_t width, int32_t y);

#endif /* _DITHER_H_ */

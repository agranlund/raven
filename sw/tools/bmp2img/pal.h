#ifndef _PAL_H_
#define _PAL_H_

#include <stdint.h>

extern int16_t pal_nvdi[256][3];

extern int16_t pal_load(int16_t pal[256][3], const char* fname);
extern int16_t pal_pen2pix(int16_t pen);
extern void pal_pixelorder(int16_t dst[256][3], int16_t src[256][3]);

#endif /* _PAL_H_ */

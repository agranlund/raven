/*-------------------------------------------------------------------------------
 * rvsnd pcm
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

#ifndef _PCMTYPES_H_
#define _PCMTYPES_H_
#include <stdbool.h>
#include <stdint.h>

#define RVPCM_FMT_16BIT         (1 << 0)
#define RVPCM_FMT_STEREO        (1 << 1)
#define RVPCM_FMT_SIGNED        (1 << 2)
#define RVPCM_FMT_INTEL         (1 << 3)

#define PCM_STOPPED             0
#define PCM_PLAYING             1
#define PCM_DRAINING            2

#define PCM_CBFLAG_LOOP         1

typedef struct _pcm_stream_t pcm_stream_t;
typedef void (*pcm_conv_t)(void* dst, pcm_stream_t* stream, uint32_t frames);
typedef void (*pcm_cb_t)(uint16_t flags);

struct _pcm_stream_t {
    uint16_t    src_fmt;
    uint16_t    src_hz;
    uint16_t    src_shift;
    uint8_t*    src_beg;
    uint8_t*    src_end;
    uint8_t*    pend_beg;
    uint8_t*    pend_end;

    uint16_t    state;
    bool        looping;

    pcm_cb_t    cb;
    pcm_conv_t  conv;

    uint8_t*    src_rd;
    uint8_t     sign;
    uint32_t    acc_pos;
    uint32_t    acc_step;
    uint32_t    src_last;       /* raw copy of the last consumed src frame */

    uint16_t    dst_fmt;
    uint16_t    dst_shift;
    uint16_t    dst_hz;
    uint16_t    dst_chunk;
    uint8_t*    dst_buf;
    uint32_t    dst_mask;
    uint32_t    dst_rd;
    uint32_t    dst_wr;
    uint32_t    dst_size;
    uint32_t    dst_end;

    bool        cb_loop;
};

#endif /* _PCMTYPES_H_ */

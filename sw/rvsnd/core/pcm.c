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

#include "pcm.h"

extern void pcm_InstallTimerC(void(*func)(void));
extern void pcmconv_m8_m8(void* dst, pcm_stream_t* stream, uint32_t frames);
extern void pcmconv_s8_m8(void* dst, pcm_stream_t* stream, uint32_t frames);
extern void pcmconv_s8_s8(void* dst, pcm_stream_t* stream, uint32_t frames);
extern void pcmconv_m16be_m8(void* dst, pcm_stream_t* stream, uint32_t frames);
extern void pcmconv_s16be_m8(void* dst, pcm_stream_t* stream, uint32_t frames);
extern void pcmconv_s16be_s8(void* dst, pcm_stream_t* stream, uint32_t frames);
extern void pcmconv_m16le_m8(void* dst, pcm_stream_t* stream, uint32_t frames);
extern void pcmconv_s16le_m8(void* dst, pcm_stream_t* stream, uint32_t frames);
extern void pcmconv_s16le_s8(void* dst, pcm_stream_t* stream, uint32_t frames);
extern void pcmconv_m16be_m16be(void* dst, pcm_stream_t* stream, uint32_t frames);
extern void pcmconv_m16be_m16le(void* dst, pcm_stream_t* stream, uint32_t frames);
extern void pcmconv_m16le_m16be(void* dst, pcm_stream_t* stream, uint32_t frames);
extern void pcmconv_m16le_m16le(void* dst, pcm_stream_t* stream, uint32_t frames);
extern void pcmconv_s16be_m16be(void* dst, pcm_stream_t* stream, uint32_t frames);
extern void pcmconv_s16be_m16le(void* dst, pcm_stream_t* stream, uint32_t frames);
extern void pcmconv_s16le_m16be(void* dst, pcm_stream_t* stream, uint32_t frames);
extern void pcmconv_s16le_m16le(void* dst, pcm_stream_t* stream, uint32_t frames);
extern void pcmconv_s16be_s16be(void* dst, pcm_stream_t* stream, uint32_t frames);
extern void pcmconv_s16be_s16le(void* dst, pcm_stream_t* stream, uint32_t frames);
extern void pcmconv_s16le_s16be(void* dst, pcm_stream_t* stream, uint32_t frames);
extern void pcmconv_s16le_s16le(void* dst, pcm_stream_t* stream, uint32_t frames);
extern void pcmconv_m8_m8_li(void* dst, pcm_stream_t* stream, uint32_t frames);

static rvdev_pcmtx_t* pcmtx = 0;
static uint16_t max_freq = 25033UL;
static uint16_t max_chns = 1;
static uint16_t max_bits = 8;
static uint16_t interp = 1;

/* -------------------------------------------------------------------- */
/* none driver, essentially disabling xbios support by failing Locksnd  */
/* -------------------------------------------------------------------- */
static const char* nonedev_names[] = {"None", "x", 0};
static rvdev_pcmtx_t nonedev = {
    0, RVDEV_PCM_OUT, 0, 0, nonedev_names, 0, 0,
    0, 0, 0, 0
};

/* -------------------------------------------------------------------- */
/* null driver                                                          */
/* -------------------------------------------------------------------- */
static pcm_stream_t* nulldev_streamtx;
static uint32_t nulldev_acctx;

static bool nulldev_stream(pcm_stream_t* stream) {
    nulldev_streamtx = stream;
    nulldev_acctx = 0;
    return true;
}

static void nulldev_update(void) {
    pcm_stream_t* s = nulldev_streamtx;
    if (s) {
        uint32_t avail = s->dst_wr - s->dst_rd;
        uint32_t bytes;
        nulldev_acctx += s->dst_hz;
        bytes = (nulldev_acctx / 200UL) << s->dst_shift;
        nulldev_acctx %= 200UL;
        if (bytes > avail) {
            bytes = avail;
        }
        s->dst_rd += bytes;
    }
}

static const char* nulldev_names[] = {"Null", 0};
static rvdev_pcmtx_t nulldev = {
    0, RVDEV_PCM_OUT, 0, 0, nulldev_names, 0, 0,
    nulldev_stream, 0, 0, nulldev_update
};


/* -------------------------------------------------------------------- */
/* stream, internal                                                     */
/* -------------------------------------------------------------------- */

#define PCM_BUF_SIZE   8192UL
#define PCM_BUF_ALIGN  256UL
#define PCM_BUF_MIN    64UL
#define PCM_BUF_TICKS  4UL

static pcm_stream_t pcm_stream;
static uint8_t pcm_buf[PCM_BUF_SIZE + PCM_BUF_ALIGN];

static void pcm_FillSilence(void* dst, uint16_t fmt, uint32_t frames) {
    uint32_t n = frames << ((fmt & RVPCM_FMT_STEREO) ? 1 : 0);
    uint16_t v = (fmt & RVPCM_FMT_SIGNED) ? 0x00 : 0x80;
    if (fmt & RVPCM_FMT_16BIT) {
        uint16_t* p = (uint16_t*)dst;
        if (!(fmt & RVPCM_FMT_INTEL)) {
            v <<= 8;
        }
        while (n--) {
            *p++ = v;
        }
    } else {
        uint8_t* p = (uint8_t*)dst;
        while (n--) {
            *p++ = (uint8_t)v;
        }
    }
}

static bool pcm_Rewind(pcm_stream_t* s) {
    uint32_t over = (uint32_t)(s->src_rd - s->src_end);
    uint32_t len = (uint32_t)(s->pend_end - s->pend_beg);
    if (!len) {
        return false;
    }
    s->src_beg = s->pend_beg;
    s->src_end = s->pend_end;
    s->src_rd = s->src_beg + (over % len);
    s->cb_loop = true;
    return true;
}

static uint32_t pcm_RunFrames(pcm_stream_t* s, uint32_t frames) {
    uint32_t rem = (uint32_t)(s->src_end - s->src_rd) >> s->src_shift;
    uint32_t n;
    if (rem > 32768UL) {
        return frames;
    }
    n = (((rem << 16) - s->acc_pos - 1) / s->acc_step) + 1;
    return (n < frames) ? n : frames;
}

uint32_t pcm_Convert(void* dst, pcm_stream_t* s, uint32_t frames) {
    uint8_t* d = (uint8_t*)dst;
    uint32_t done = 0;

    while (frames) {
        uint32_t n;
        if (s->src_rd >= s->src_end) {
            if (!s->looping || !pcm_Rewind(s)) {
                if (s->state == PCM_PLAYING) {
                    s->state = PCM_DRAINING;
                }
                pcm_FillSilence(d, s->dst_fmt, frames);
                return done;
            }
            continue;
        }
        n = pcm_RunFrames(s, frames);
        s->conv(d, s, n);
        d += n << s->dst_shift;
        frames -= n;
        done += n;
    }
    return done;
}

static const pcm_conv_t pcm_convtab[7][4] = {
    { pcmconv_m8_m8,        0, pcmconv_s8_m8,        pcmconv_s8_s8        },
    { pcmconv_m16be_m8,     0, pcmconv_s16be_m8,     pcmconv_s16be_s8     },
    { pcmconv_m16le_m8,     0, pcmconv_s16le_m8,     pcmconv_s16le_s8     },
    { pcmconv_m16be_m16be,  0, pcmconv_s16be_m16be,  pcmconv_s16be_s16be  },
    { pcmconv_m16be_m16le,  0, pcmconv_s16be_m16le,  pcmconv_s16be_s16le  },
    { pcmconv_m16le_m16be,  0, pcmconv_s16le_m16be,  pcmconv_s16le_s16be  },
    { pcmconv_m16le_m16le,  0, pcmconv_s16le_m16le,  pcmconv_s16le_s16le  }
};

static const pcm_conv_t pcm_convtab_li[7][4] = {
    { pcmconv_m8_m8_li,     0, pcmconv_s8_m8,        pcmconv_s8_s8        },
    { pcmconv_m16be_m8,     0, pcmconv_s16be_m8,     pcmconv_s16be_s8     },
    { pcmconv_m16le_m8,     0, pcmconv_s16le_m8,     pcmconv_s16le_s8     },
    { pcmconv_m16be_m16be,  0, pcmconv_s16be_m16be,  pcmconv_s16be_s16be  },
    { pcmconv_m16be_m16le,  0, pcmconv_s16be_m16le,  pcmconv_s16be_s16le  },
    { pcmconv_m16le_m16be,  0, pcmconv_s16le_m16be,  pcmconv_s16le_s16be  },
    { pcmconv_m16le_m16le,  0, pcmconv_s16le_m16le,  pcmconv_s16le_s16le  }
};

static bool pcm_SelectConverter(pcm_stream_t* s) {
    uint16_t group, chan, i;
    bool src16 = (s->src_fmt & RVPCM_FMT_16BIT) ? true : false;
    bool dst16 = (s->dst_fmt & RVPCM_FMT_16BIT) ? true : false;
    uint16_t srcle = (s->src_fmt & RVPCM_FMT_INTEL) ? 1 : 0;
    uint16_t dstle = (s->dst_fmt & RVPCM_FMT_INTEL) ? 1 : 0;

    if (dst16 && !src16) {
        return false;
    }

    group = src16 ? (dst16 ? (3 + (srcle << 1) + dstle) : (1 + srcle)) : 0;
    chan  = (s->src_fmt & RVPCM_FMT_STEREO) ? 2 : 0;
    chan |= (s->dst_fmt & RVPCM_FMT_STEREO) ? 1 : 0;

    s->src_shift = (src16 ? 1 : 0) + ((chan & 2) ? 1 : 0);
    s->dst_shift = (dst16 ? 1 : 0) + ((chan & 1) ? 1 : 0);

    s->acc_pos = 0;
    s->acc_step = ((uint32_t)s->src_hz << 16) / s->dst_hz;
    if (!s->acc_step) {
        return false;
    }
    if (interp && (s->acc_step < 0x20000UL) && (s->acc_step != 0x10000UL)) {
        s->conv = pcm_convtab_li[group][chan];
    } else {
        s->conv = pcm_convtab[group][chan];
    }
    if (!s->conv) {
        return false;
    }
    s->sign = ((s->src_fmt ^ s->dst_fmt) & RVPCM_FMT_SIGNED) ? 0x80 : 0x00;

    s->src_last = 0;
    for (i = 0; i < (1 << s->src_shift); i++) {
        ((uint8_t*)&s->src_last)[i] = s->src_rd[i];
    }
    return true;
}

static bool pcm_CalcBufferSize(pcm_stream_t* s) {
    uint32_t chunk = s->dst_chunk;
    uint32_t want = (((uint32_t)s->dst_hz << s->dst_shift) * PCM_BUF_TICKS) / 200UL;
    uint32_t size = PCM_BUF_MIN;

    if ((chunk == 0) || (chunk & (chunk - 1)) || ((chunk << 1) > PCM_BUF_SIZE)) {
        return false;
    }
    if (want < (chunk << 1)) {
        want = chunk << 1;
    }
    while ((size < want) && (size < PCM_BUF_SIZE)) {
        size <<= 1;
    }
    s->dst_size = size;
    s->dst_mask = size - 1;
    s->dst_buf = (uint8_t*)(((uint32_t)pcm_buf + PCM_BUF_ALIGN - 1) & ~(PCM_BUF_ALIGN - 1));
    return true;
}

static void pcm_FillBuffer(pcm_stream_t* s) {
    uint32_t frames;
    uint32_t wr = s->dst_wr;
    uint32_t rd = s->dst_rd;
    uint32_t used = wr - rd;

    if (used > s->dst_size) {
        uint32_t fm = (1UL << s->dst_shift) - 1;
        wr = (rd + fm) & ~fm;
        used = wr - rd;
    }

    frames = (s->dst_size - used) >> s->dst_shift;
    while (frames) {
        uint32_t pos = wr & s->dst_mask;
        uint32_t n = (s->dst_size - pos) >> s->dst_shift;
        uint16_t st = s->state;
        uint32_t done;
        if (n > frames) { n = frames; }
        if (n == 0) { break; }
        done = pcm_Convert(s->dst_buf + pos, s, n);
        if (st == PCM_PLAYING && s->state == PCM_DRAINING) {
            s->dst_end = wr + (done << s->dst_shift);
        }
        wr += n << s->dst_shift;
        frames -= n;
    }
    s->dst_wr = wr;
}

/* -------------------------------------------------------------------- */
/* stream, public                                                       */
/* -------------------------------------------------------------------- */

void pcm_Play(uint16_t fmt, uint32_t hz, void* beg, void* end, bool loop) {
    uint16_t sr;
    pcm_stream_t* s = &pcm_stream;
    if (pcmtx == 0) {
        return;
    }

    sr = sys_di();
    pcm_Stop();

    s->src_fmt = fmt;
    s->src_hz = hz;
    s->src_beg = (uint8_t*)beg;
    s->src_end = (uint8_t*)end;
    s->src_rd = s->src_beg;
    s->pend_beg = s->src_beg;
    s->pend_end = s->src_end;
    s->looping = loop;
    s->dst_fmt = fmt;
    s->dst_hz = hz;
    s->dst_chunk = 1;
    s->dst_rd = 0;
    s->dst_wr = 0;

    if (s->dst_hz > max_freq) {
        s->dst_hz = max_freq;
    }

    if ((s->dst_fmt & RVPCM_FMT_16BIT) && (max_bits < 16)) {
        s->dst_fmt &= ~RVPCM_FMT_16BIT;
    }

    if ((s->dst_fmt & RVPCM_FMT_STEREO) && (max_chns < 2)) {
        s->dst_fmt &= ~RVPCM_FMT_STEREO;
    }

    if (!pcmtx->stream || !pcmtx->stream(s)) {
        sys_ei(sr);
        return;
    }

    dprintf(("src fmt = %04x %ld\n", s->src_fmt, (int32_t)s->src_hz));
    dprintf(("dst fmt = %04x %ld\n", s->dst_fmt, (int32_t)s->dst_hz));

    if (!pcm_SelectConverter(s)) {
        sys_ei(sr);
        return;
    }
    if (!pcm_CalcBufferSize(s)) {
        sys_ei(sr);
        return;
    }

    s->state = PCM_PLAYING;
    pcm_FillBuffer(s);
    if (pcmtx->start) {
        pcmtx->start();
    }
    sys_ei(sr);
}

void pcm_Stop(void) {
    uint16_t sr = sys_di();
    pcm_stream_t* s = &pcm_stream;
    if (s->state != PCM_STOPPED) {
        s->state = PCM_STOPPED;
        s->cb_loop = false;
        if (pcmtx && pcmtx->stop) {
            pcmtx->stop();
        }
    }
    sys_ei(sr);
}

/* true until the tail has drained out of the ring */
bool pcm_IsPlaying(void) {
    return (pcm_stream.state != PCM_STOPPED) ? true : false;
}

void pcm_SetBuffer(void* beg, void* end) {
    uint16_t sr = sys_di();
    pcm_stream_t* s = &pcm_stream;
    s->pend_beg = beg;
    s->pend_end = end;
    sys_ei(sr);
}

void pcm_SetLoop(bool loop) {
    pcm_stream.looping = loop;
}

void pcm_SetCallback(pcm_cb_t fn) {
    pcm_stream.cb = fn;
}

void pcm_Tick(void) {
    pcm_stream_t* s = &pcm_stream;
    if (s->state == PCM_STOPPED) {
        return;
    }
    pcm_FillBuffer(s);
    if (pcmtx && pcmtx->update) {
        pcmtx->update();
    }
    if (s->cb_loop) {
        s->cb_loop = false;
        if (s->cb) {
            s->cb(PCM_CBFLAG_LOOP);
        }
    }
    if (s->state == PCM_DRAINING && (int32_t)(s->dst_rd - s->dst_end) >= 0) {
        pcm_Stop();
        if (s->cb) {
            s->cb(0);
        }
    }
}

void* pcm_GetPos(void** beg, void** end) {
    pcm_stream_t* s = &pcm_stream;
    uint32_t buffered, back, off, len;
    uint8_t* pos;
    uint16_t sr = sys_di();

    if (beg) {
        *beg = s->src_beg;
    }
    if (end) {
        *end = s->src_end;
    }

    if (s->state == PCM_STOPPED) {
        sys_ei(sr);
        return s->src_beg;
    }

    buffered = ((s->state == PCM_DRAINING) ? s->dst_end : s->dst_wr) - s->dst_rd;
    if (buffered > s->dst_size) {
        buffered = 0;
    }
    buffered >>= s->dst_shift;
    back = buffered * (s->acc_step >> 16) + ((buffered * (s->acc_step & 0xffffUL)) >> 16);
    back <<= s->src_shift;

    off = (uint32_t)(s->src_rd - s->src_beg);
    len = (uint32_t)(s->src_end - s->src_beg);
    if (back <= off) {
        pos = s->src_rd - back;
    } else if (s->looping && len) {
        back = (back - off) % len;
        pos = back ? (s->src_end - back) : s->src_beg;
    } else {
        pos = s->src_beg;
    }
    sys_ei(sr);
    return pos;
}

bool pcm_Init(void) {
    ini_t ini;
    if (ini_GetSection(&ini, &sys.ini, "pcm")) {
        max_freq = ini_GetInt(&ini, "max_freq", max_freq);
        max_chns = ini_GetInt(&ini, "max_chns", max_chns);
        max_bits = ini_GetInt(&ini, "max_bits", max_bits);
        interp   = ini_GetInt(&ini, "interp", interp);
    }
    driver_AddDevice(rvdev_base(&nonedev));
    driver_AddDevice(rvdev_base(&nulldev));
    pcm_SetTxDevice(&nonedev);
    pcm_InstallTimerC(pcm_Tick);
    return true;
}

void pcm_SetTxDevice(rvdev_pcmtx_t* dev) {
    uint16_t prev_state = 0;
    bool prev_loop = 0;

    uint16_t sr = sys_di();
    pcm_stream_t* s = &pcm_stream;
    prev_state = s->state;
    prev_loop = s->looping;

    pcm_Stop();

    dev = dev ? dev : &nonedev;
    if (dev != pcmtx) {
        if (pcmtx) {
            if (pcmtx->stream) {
                pcmtx->stream(0);
            }
            if (pcmtx->close) {
                pcmtx->close();
            }
        }
        pcmtx = dev;
        if (pcmtx) {
            if (pcmtx->open) {
                pcmtx->open();
            }
            if (prev_state & PCM_PLAYING) {
                pcm_Play(s->src_fmt, s->src_hz, s->src_beg, s->src_end, prev_loop);
            }
        }
    }
    sys_ei(sr);
}

rvdev_pcmtx_t* pcm_GetTxDevice(void) {
    return pcmtx;
}

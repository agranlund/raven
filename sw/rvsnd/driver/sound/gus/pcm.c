/*-------------------------------------------------------------------------------
 * rvsnd : isa ultrasound driver
 * (c)2025 Anders Granlund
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
#include "driver.h"
#include "isa/isa.h"
#include "gus.h"

/* todo: push to hw from an interrupt instead of update cb */

extern void voice_freq(int8_t id, uint16_t hz);
extern void voice_volume(int8_t id, uint16_t volume, uint8_t balance);
extern void voice_start(int8_t id, uint8_t mode, uint32_t start, uint32_t end);
extern void voice_stop(int8_t id);
extern uint32_t voice_pos(int8_t id);


typedef struct {
    int8_t id_left;
    int8_t id_right;
    uint16_t stereo;
    uint16_t burst;
    uint32_t addr_left;
    uint32_t addr_right;
    uint32_t mask;
    uint32_t chunk;
    uint32_t lead;
    uint32_t tickbytes;
    uint32_t pushed;
    uint32_t played;
    uint32_t lastpos;
    uint32_t lasttick;
} gus_voice_t;
static gus_voice_t voice;
static pcm_stream_t* streamtx;
static void (*pcmtx_upload)(void);

/* mixer 0-15 to voice volume, 1.5dB steps */
static const uint8_t gf1_mixvol[16] = {
    0, 23, 27, 32, 38, 45, 54, 64, 76, 90, 107, 128, 152, 180, 214, 255
};

static void pcmtx_clear(void) {
    uint32_t addr = voice.addr_left;
    uint32_t size = (voice.mask + 1) << voice.stereo;

    while (size--) {
        uint16_t addr_lo = (uint16_t) addr;
        *gus.reg_select = 0x44;
        *gus.data8 = (uint8_t)(addr >> 16);
        *gus.reg_select = 0x43;
        *gus.data16 = (uint16_t)((addr_lo << 8) | (addr_lo >> 8));
        *gus.dram = 0x00;
        addr++;
    }
}

static void pcmtx_volume(uint16_t vol) {
    if (voice.stereo) {
        voice_volume(voice.id_left,  vol,  0);
        voice_volume(voice.id_right, vol, 15);
    } else {
        voice_volume(voice.id_left,  vol,  7);
    }
}


/* -------------------------------------------------------------------- */
/* amd: 16bit dram writes with auto increment                           */
/* -------------------------------------------------------------------- */

static void upload_amd_mono(void) {
    uint16_t addr_lo, size;
    uint16_t* src;
    volatile uint16_t* gus_data = gus.data16;
    uint32_t addr = voice.addr_left + (voice.pushed & voice.mask);

    *gus.reg_select = 0x44;
    size = (uint16_t)(voice.chunk >> 3);
    *gus.data8 = (uint8_t)(addr >> 16);

    *gus.reg_select = 0x43;
    addr_lo = (uint16_t) addr;
    *gus_data = (uint16_t)((addr_lo << 8) | (addr_lo >> 8));

    src = (uint16_t*)&streamtx->dst_buf[voice.pushed & streamtx->dst_mask];
    *gus.reg_select = 0x51;

    while (size--) {
        *gus_data = *src++;
        *gus_data = *src++;
        *gus_data = *src++;
        *gus_data = *src++;
    }
}

static void upload_amd_stereo8(void) {
    uint16_t addr_lo, size;
    uint32_t d;
    uint32_t* src;
    uint32_t* src_beg = (uint32_t*)&streamtx->dst_buf[(voice.pushed << 1) & streamtx->dst_mask];
    volatile uint16_t* gus_data = gus.data16;
    uint32_t addr = voice.addr_left + (voice.pushed & voice.mask);

    *gus.reg_select = 0x44;
    *gus.data8 = (uint8_t)(addr >> 16);

    /* left: L0 R0 L1 R1 -> L0 L1 */
    *gus.reg_select = 0x43;
    addr_lo = (uint16_t) addr;
    *gus_data = (uint16_t)((addr_lo << 8) | (addr_lo >> 8));
    *gus.reg_select = 0x51;
    size = (uint16_t)(voice.chunk >> 3);
    src = src_beg;
    while (size--) {
        d = *src++; *gus_data = (uint16_t)(((d >> 16) & 0xFF00UL) | ((d >> 8) & 0x00FFUL));
        d = *src++; *gus_data = (uint16_t)(((d >> 16) & 0xFF00UL) | ((d >> 8) & 0x00FFUL));
        d = *src++; *gus_data = (uint16_t)(((d >> 16) & 0xFF00UL) | ((d >> 8) & 0x00FFUL));
        d = *src++; *gus_data = (uint16_t)(((d >> 16) & 0xFF00UL) | ((d >> 8) & 0x00FFUL));
    }

    /* right: L0 R0 L1 R1 -> R0 R1 */
    *gus.reg_select = 0x43;
    addr_lo = (uint16_t)(voice.addr_right + (voice.pushed & voice.mask));
    *gus_data = (uint16_t)((addr_lo << 8) | (addr_lo >> 8));
    *gus.reg_select = 0x51;
    size = (uint16_t)(voice.chunk >> 3);
    src = src_beg;
    while (size--) {
        d = *src++; *gus_data = (uint16_t)(((d >> 8) & 0xFF00UL) | (d & 0x00FFUL));
        d = *src++; *gus_data = (uint16_t)(((d >> 8) & 0xFF00UL) | (d & 0x00FFUL));
        d = *src++; *gus_data = (uint16_t)(((d >> 8) & 0xFF00UL) | (d & 0x00FFUL));
        d = *src++; *gus_data = (uint16_t)(((d >> 8) & 0xFF00UL) | (d & 0x00FFUL));
    }
}

static void upload_amd_stereo16(void) {
    uint16_t addr_lo, size;
    uint32_t* src;
    uint32_t* src_beg = (uint32_t*)&streamtx->dst_buf[(voice.pushed << 1) & streamtx->dst_mask];
    volatile uint16_t* gus_data = gus.data16;
    uint32_t addr = voice.addr_left + (voice.pushed & voice.mask);

    *gus.reg_select = 0x44;
    *gus.data8 = (uint8_t)(addr >> 16);

    /* left: high word */
    *gus.reg_select = 0x43;
    addr_lo = (uint16_t) addr;
    *gus_data = (uint16_t)((addr_lo << 8) | (addr_lo >> 8));
    *gus.reg_select = 0x51;
    size = (uint16_t)(voice.chunk >> 3);
    src = src_beg;
    while (size--) {
        *gus_data = (uint16_t)(*src++ >> 16);
        *gus_data = (uint16_t)(*src++ >> 16);
        *gus_data = (uint16_t)(*src++ >> 16);
        *gus_data = (uint16_t)(*src++ >> 16);
    }

    /* right: low word */
    *gus.reg_select = 0x43;
    addr_lo = (uint16_t)(voice.addr_right + (voice.pushed & voice.mask));
    *gus_data = (uint16_t)((addr_lo << 8) | (addr_lo >> 8));
    *gus.reg_select = 0x51;
    size = (uint16_t)(voice.chunk >> 3);
    src = src_beg;
    while (size--) {
        *gus_data = (uint16_t)(*src++);
        *gus_data = (uint16_t)(*src++);
        *gus_data = (uint16_t)(*src++);
        *gus_data = (uint16_t)(*src++);
    }
}


/* -------------------------------------------------------------------- */
/* gf1: 8bit dram writes, address per byte                              */
/* -------------------------------------------------------------------- */

static void upload_gf1_mono(void) {
    uint16_t addr_lo, size;
    uint8_t* src;
    volatile uint16_t* gus_addr = gus.data16;
    volatile uint8_t* gus_data = gus.dram;
    uint32_t addr = voice.addr_left + (voice.pushed & voice.mask);

    *gus.reg_select = 0x44;
    size = (uint16_t)(voice.chunk >> 2);
    *gus.data8 = (uint8_t)(addr >> 16);
    addr_lo = (uint16_t) addr;
    *gus.reg_select = 0x43;
    src = &streamtx->dst_buf[voice.pushed & streamtx->dst_mask];

    while (size--) {
        *gus_addr = (uint16_t)((addr_lo << 8) | (addr_lo >> 8)); *gus_data = *src++; addr_lo++;
        *gus_addr = (uint16_t)((addr_lo << 8) | (addr_lo >> 8)); *gus_data = *src++; addr_lo++;
        *gus_addr = (uint16_t)((addr_lo << 8) | (addr_lo >> 8)); *gus_data = *src++; addr_lo++;
        *gus_addr = (uint16_t)((addr_lo << 8) | (addr_lo >> 8)); *gus_data = *src++; addr_lo++;
    }
}

static void upload_gf1_stereo8(void) {
    uint16_t addr_lo, size, a, r;
    uint8_t* src;
    volatile uint16_t* gus_addr = gus.data16;
    volatile uint8_t* gus_data = gus.dram;
    uint32_t addr = voice.addr_left + (voice.pushed & voice.mask);

    /* right voice address offset */
    r = (uint16_t)(voice.addr_right - voice.addr_left);
    r = (uint16_t)((r << 8) | (r >> 8));

    *gus.reg_select = 0x44;
    size = (uint16_t)(voice.chunk >> 0);
    *gus.data8 = (uint8_t)(addr >> 16);
    addr_lo = (uint16_t) addr;
    *gus.reg_select = 0x43;
    src = &streamtx->dst_buf[(voice.pushed << 1) & streamtx->dst_mask];

    while (size--) {
        a = (uint16_t)((addr_lo << 8) | (addr_lo >> 8));
        addr_lo++;
        *gus_addr = a;
        *gus_data = *src++;
        *gus_addr = a + r;
        *gus_data = *src++;
    }
}

static void upload_gf1_stereo16(void) {
    uint16_t addr_lo, size, a, r, r1;
    uint8_t* src;
    volatile uint16_t* gus_addr = gus.data16;
    volatile uint8_t* gus_data = gus.dram;
    uint32_t addr = voice.addr_left + (voice.pushed & voice.mask);

    /* right voice address offset */
    r = (uint16_t)(voice.addr_right - voice.addr_left);
    r = (uint16_t)((r << 8) | (r >> 8));
    r1 = r + 0x100;

    *gus.reg_select = 0x44;
    size = (uint16_t)(voice.chunk >> 2);
    *gus.data8 = (uint8_t)(addr >> 16);
    addr_lo = (uint16_t) addr;
    *gus.reg_select = 0x43;
    src = &streamtx->dst_buf[(voice.pushed << 1) & streamtx->dst_mask];

    while (size--) {
        a = (uint16_t)((addr_lo << 8) | (addr_lo >> 8)); addr_lo += 2;
        *gus_addr = a;          *gus_data = *src++;
        *gus_addr = a + 0x100;  *gus_data = *src++;
        *gus_addr = a + r;      *gus_data = *src++;
        *gus_addr = a + r1;     *gus_data = *src++;
        a = (uint16_t)((addr_lo << 8) | (addr_lo >> 8)); addr_lo += 2;
        *gus_addr = a;          *gus_data = *src++;
        *gus_addr = a + 0x100;  *gus_data = *src++;
        *gus_addr = a + r;      *gus_data = *src++;
        *gus_addr = a + r1;     *gus_data = *src++;
    }
}


/* -------------------------------------------------------------------- */
/* pcm                                                                  */
/* -------------------------------------------------------------------- */

static void pcmtx_push(void) {
    uint16_t n;
    uint32_t lead = voice.pushed - voice.played;
    int32_t avail = (int32_t)((streamtx->dst_wr >> voice.stereo) - voice.pushed);

    if ((lead > voice.lead) || (avail < (int32_t)voice.chunk)) {
        return;
    }
    n = (uint16_t)(((voice.lead - lead) / voice.chunk) + 1);
    if (((uint32_t)avail / voice.chunk) < n) {
        n = (uint16_t)((uint32_t)avail / voice.chunk);
    }
    if (n > voice.burst) {
        n = voice.burst;
    }

    if (n) {
        uint8_t lmci = 0;
        if (gus.amd) {
            *gus.reg_select = 0x53;
            lmci = *gus.data8;
            *gus.data8 = (uint8_t)((lmci | 0x01) & 0x4d);
        }

        do {
            pcmtx_upload();
            voice.pushed += voice.chunk;
        } while (--n);

        if (gus.amd) {
            *gus.reg_select = 0x53;
            *gus.data8 = lmci;
        }
    }
}

static void pcmtx_update(void) {
    uint32_t pos = voice_pos(voice.id_left) - voice.addr_left;
    uint32_t moved = (pos - voice.lastpos) & voice.mask;
    uint32_t curtick = *((volatile uint32_t*)0x4ba);
    uint32_t expect = (curtick - voice.lasttick) * voice.tickbytes;
    voice.lastpos = pos;
    voice.lasttick = curtick;

    /* running late */
    if (expect > moved + (voice.mask >> 1)) {
        moved += ((expect - moved + (voice.mask >> 1)) & ~voice.mask);
    }
    voice.played += moved;

    /* underrun */
    if ((int32_t)(voice.played - voice.pushed) > 0) {
        voice.pushed = (voice.played + voice.chunk - 1) & ~(voice.chunk - 1);
    }

    pcmtx_push();
    streamtx->dst_rd = voice.pushed << voice.stereo;

    if (!gus.amd) {
        static uint16_t vol = 0;
        if (gus.vol_gf1 != vol) {
            pcmtx_volume(gf1_mixvol[gus.vol_gf1]);
            vol = gus.vol_gf1;
        }
    }
}

static void pcmtx_start(void) {
    uint8_t mode;
    uint16_t sr = setsr(0x2700);
    dprintf(("gus_pcmtx_start\n"));
    mode = streamtx->dst_fmt & RVPCM_FMT_16BIT ? 0x0C : 0x08;
    voice.lasttick = *((volatile uint32_t*)0x4ba);
    voice_start(voice.id_left, mode, voice.addr_left, voice.addr_left + voice.mask);
    if (voice.stereo) {
        voice_start(voice.id_right, mode, voice.addr_right, voice.addr_right + voice.mask);
    }
    setsr(sr);
}

static void pcmtx_stop(void) {
    uint16_t sr = setsr(0x2700);
    dprintf(("gus_pcmtx_stop\n"));
    voice_stop(voice.id_left);
    if (voice.stereo) {
        voice_stop(voice.id_right);
    }
    setsr(sr);
}

static bool pcmtx_stream(pcm_stream_t* stream) {
    uint16_t sr = setsr(0x2700);
    dprintf(("gus_pcmtx_stream %08lx\n", (uint32_t)stream));
    streamtx = stream;
    if (stream) {

        /* temp: picogus upload is expensive. 
        /* kill stereo and 16bit for now until we have a better settings GUI */
        if (!gus.amd) {
            stream->dst_fmt &= ~RVPCM_FMT_16BIT;
            stream->dst_fmt &= ~RVPCM_FMT_STEREO;
        }


        voice.stereo = (stream->dst_fmt & RVPCM_FMT_STEREO) ? 1 : 0;
        voice.chunk = 64;
        stream->dst_chunk = voice.chunk << voice.stereo;
        stream->dst_fmt |= RVPCM_FMT_SIGNED;
        stream->dst_fmt |= RVPCM_FMT_INTEL;

        voice.id_left = 0;
        voice.id_right = 1;
        voice.addr_left = 0;
        voice.mask = 2048 - 1;
        voice.addr_right = voice.addr_left + voice.mask + 1;
        voice.tickbytes = ((uint32_t)stream->dst_hz << ((stream->dst_fmt & RVPCM_FMT_16BIT) ? 1 : 0)) / 200UL;
        voice.lead = voice.tickbytes * 4UL;
        if (voice.lead > (voice.mask + 1 - (voice.chunk << 1))) {
            voice.lead = voice.mask + 1 - (voice.chunk << 1);
        }
        voice.burst = (uint16_t)(((voice.tickbytes * 3UL) / voice.chunk) + 1);
        voice.pushed = 0;
        voice.played = 0;
        voice.lastpos = 0;
        voice.lasttick = *((volatile uint32_t*)0x4ba);

        if (voice.stereo) {
            if (stream->dst_fmt & RVPCM_FMT_16BIT) {
                pcmtx_upload = gus.amd ? upload_amd_stereo16 : upload_gf1_stereo16;
            } else {
                pcmtx_upload = gus.amd ? upload_amd_stereo8 : upload_gf1_stereo8;
            }
        } else {
            pcmtx_upload = gus.amd ? upload_amd_mono : upload_gf1_mono;
        }

        pcmtx_clear();
/*        pcmtx_push();*/

        if (gus.amd) {
            pcmtx_volume(255);
        } else {
            pcmtx_volume(gf1_mixvol[gus.vol_gf1]);
        }
        voice_freq(voice.id_left, streamtx->dst_hz);
        if (voice.stereo) {
            voice_freq(voice.id_right, streamtx->dst_hz);
        }

    } else {

    }
    setsr(sr);
    return true;
}

static bool pcmtx_open(void) {
    dprintf(("gus_pcmtx_open\n"));
    return true;
}

static void pcmtx_close(void) {
    dprintf(("gus_pcmtx_close\n"));
}

bool gus_create_pcm(rvdev_pcmtx_t* out) {
    dprintf(("gus_pcmtx_init\n"));
    out->open = pcmtx_open;
    out->close = pcmtx_close;
    out->stream = pcmtx_stream;
    out->start = pcmtx_start;
    out->stop = pcmtx_stop;
    out->update = pcmtx_update;
    return true;
}

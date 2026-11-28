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


extern void voice_freq(int8_t id, uint16_t hz);
extern void voice_volume(int8_t id, uint16_t volume, uint8_t balance);
extern void voice_start(int8_t id, uint8_t mode, uint32_t start, uint32_t end);
extern void voice_stop(int8_t id);
extern uint32_t voice_pos(int8_t id);

typedef struct {
    int8_t id;
    uint32_t addr;
    uint32_t mask;
    uint32_t pushed;
    uint32_t played;
    uint32_t lastpos;
} gus_voice_t;
static gus_voice_t voice;
static pcm_stream_t* streamtx;

/* mixer 0-15 to linear voice volume, 1.5dB steps */
static const uint8_t gf1_mixvol[16] = {
    0, 23, 27, 32, 38, 45, 54, 64, 76, 90, 107, 128, 152, 180, 214, 255
};

static void pcmtx_clear(void) {
    uint32_t addr = voice.addr;
    uint32_t size = voice.mask + 1;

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


static void pcmtx_push(void) {
    int32_t max = ((int32_t)streamtx->dst_chunk) << 2;
    int32_t lead = (int32_t)(voice.pushed - voice.played);

    if (lead < max) {
        if (gus.amd) {
            uint8_t lmci;
            volatile uint16_t* gus_data = gus.data16;
            *gus.reg_select = 0x53;
            lmci = *gus.data8;
            *gus.data8 = (uint8_t)((lmci | 0x01) & 0x4d);

            for (; lead < max; lead += streamtx->dst_chunk) {
                uint16_t addr_lo, size;
                uint16_t* src;

                uint32_t addr = voice.addr + (voice.pushed & voice.mask);
                *gus.reg_select = 0x44;
                size = (streamtx->dst_chunk >> 3);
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
                voice.pushed += streamtx->dst_chunk;
            }
            *gus.reg_select = 0x53;
            *gus.data8 = lmci;
        }
        else {
            volatile uint16_t* gus_addr = gus.data16;
            volatile uint8_t* gus_data = gus.dram;

            for (; lead < max; lead += streamtx->dst_chunk) {
                uint16_t addr_lo, size;
                uint8_t* src;

                uint32_t addr = voice.addr + (voice.pushed & voice.mask);
                *gus.reg_select = 0x44;
                size = (streamtx->dst_chunk >> 2);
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
                voice.pushed += streamtx->dst_chunk;
            }
        }
    }
}

static void pcmtx_update(void) {
    uint32_t pos = voice_pos(voice.id) - voice.addr;
    voice.played += ((pos - voice.lastpos) & voice.mask);
    voice.lastpos = pos;
    pcmtx_push();
    streamtx->dst_rd = voice.pushed;

    if (!gus.amd) {
        static uint16_t vol = 0;
        if (gus.vol_gf1 != vol) {
            voice_volume(voice.id, gf1_mixvol[gus.vol_gf1], 7);
            vol = gus.vol_gf1;
        }
    }
}

static void pcmtx_start(void) {
    uint8_t mode;
    uint16_t sr = setsr(0x2700);
    dprintf(("gus_pcmtx_start\n"));
    mode = streamtx->dst_fmt & RVPCM_FMT_16BIT ? 0x0C : 0x08;
    voice_start(voice.id, mode, voice.addr, voice.addr + voice.mask);
    setsr(sr);
}

static void pcmtx_stop(void) {
    uint16_t sr = setsr(0x2700);
    dprintf(("gus_pcmtx_stop\n"));
    voice_stop(voice.id);
    setsr(sr);
}

static bool pcmtx_stream(pcm_stream_t* stream) {
    uint16_t sr = setsr(0x2700);
    dprintf(("gus_pcmtx_stream %08lx\n", (uint32_t)stream));
    streamtx = stream;
    if (stream) {
        stream->dst_chunk = 256;
        stream->dst_fmt = RVPCM_FMT_SIGNED;

        voice.id = 0;
        voice.addr = 0;
        voice.mask = 2048 - 1;
        voice.pushed = 0;
        voice.played = 0;
        voice.lastpos = 0;

        pcmtx_clear();
/*        pcmtx_push();*/

        if (gus.amd) {
            voice_volume(voice.id, 255, 7);
        } else {
            voice_volume(voice.id, gf1_mixvol[gus.vol_gf1], 7);
        }
        voice_freq(voice.id, streamtx->dst_hz);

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

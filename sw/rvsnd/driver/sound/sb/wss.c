/*-------------------------------------------------------------------------------
 * rvsnd : isa soundblaster driver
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
#include "sb.h"

#define WSS_REG_INDEX   0x4
#define WSS_REG_DATA    0x5
#define WSS_REG_STATUS  0x6
#define WSS_REG_PIO     0x7

static void wss_codec_outp(uint8_t idx, uint8_t data) {
    wss.base[WSS_REG_INDEX] = idx;
    wss.base[WSS_REG_DATA] = data;
}

static uint8_t wss_codec_inp(uint8_t idx) {
    wss.base[WSS_REG_INDEX] = idx;
    return wss.base[WSS_REG_DATA];
}

/* -------------------------------------------------------------------- */
/* detect                                                               */
/* -------------------------------------------------------------------- */

bool wss_detect(wss_info_t* out, uint16_t port) {
    uint8_t old04,old05,test;

    dprintf(("wss_detect %04x\n", port));

    /* backup old ioport values */
    old04 = bus->inp(port+0x04);
    bus->outp(port+0x04, 0x00);
    old05 = bus->inp(port+0x05);

    /* test write/read to wss mixer register */
    memset((void*)out, 0, sizeof(wss_info_t));
    bus->outp(port+0x04, 0x00);
    bus->outp(port+0x05, bus->inp(port+0x05) | 0x0f);
    bus->outp(port+0x04, 0x00);
    test = bus->inp(port+0x05);
    if ((test & 0x0f) == 0x0f) {
        bus->outp(port+0x04, 0x00);
        bus->outp(port+0x05, bus->inp(port+0x05) & 0xf0);
        bus->outp(port+0x04, 0x00);
        test = bus->inp(port+0x05);
        if ((test & 0x0f) == 0) {
            out->port = port;
            out->base = (volatile uint8_t*)(bus->iobase + port);
        }
    }

    /* restore ioport values */
    bus->outp(port+0x04, 0x00);
    bus->outp(port+0x05, old05);
    bus->outp(port+0x04, old04);

    /* cs4231 class: I12 bit6 enables mode2 */
    if (out->port) {
        uint8_t old12;
        bus->outp(port+0x04, 0x0C);
        old12 = bus->inp(port+0x05);
        bus->outp(port+0x05, old12 | 0x40);
        test = bus->inp(port+0x05);
        out->mode2 = (test & 0x40) ? true : false;
        if (out->mode2) {
            uint8_t i25;
            bus->outp(port+0x04, 0x19);
            i25 = bus->inp(port+0x05);
            dprintf((" wss: I12 %02x, I25 %02x\n", old12, i25));
            bus->outp(port+0x04, 0x0C);
        } else {
            dprintf((" wss: I12 %02x\n", old12));
        }
        bus->outp(port+0x05, old12);
        bus->outp(port+0x04, old04);
    }
    return (out->port != 0) ? true : false;
}


/* -------------------------------------------------------------------- */
/* mixer                                                                */
/* -------------------------------------------------------------------- */

static rvmixctrl_t wss_mixer_ctrls[] = {
    { "PCM",    0x0006, 6, RVMIX_XBIOS_PCM      },  /* dac                  */
    { "FM",     0x0002, 5, RVMIX_XBIOS_FM       },  /* aux1                 */
    { "CD",     0x0004, 5, RVMIX_XBIOS_CD       },  /* aux2                 */
    { "Line",   0x0012, 5, RVMIX_XBIOS_LINE     },  /* line, mode2          */
    { 0,        0,      0, 0                    }
};

void wss_mixer_set(uint16_t idx, uint16_t data) {
    uint16_t sr = setsr(0x2700);
    switch (idx) {
        case 0x0006: {  /* dac: 0 = mute, 63 = 0dB */
            uint8_t vol = min(data, 63);
            vol = (vol == 0) ? 0x80 : (63 - vol);
            wss_codec_outp(0x06, vol);
            wss_codec_outp(0x07, vol);
        } break;
        case 0x0002:    /* aux1 */
        case 0x0004:    /* aux2 */
        case 0x0012: {  /* line: 0 = mute, 31 = +12dB */
            uint8_t vol = min(data, 31);
            vol = (vol == 0) ? 0x80 : (31 - vol);
            wss_codec_outp(idx + 0, vol);
            wss_codec_outp(idx + 1, vol);
        } break;
    }
    setsr(sr);
}

uint16_t wss_mixer_get(uint16_t idx) {
    uint16_t ret = 0;
    uint16_t sr = setsr(0x2700);
    switch (idx) {
        case 0x0006: {  /* dac */
            uint16_t l = wss_codec_inp(0x06);
            uint16_t r = wss_codec_inp(0x07);
            l = (l & 0x80) ? 0 : (63 - (l & 0x3f));
            r = (r & 0x80) ? 0 : (63 - (r & 0x3f));
            ret = ((l + r) >> 1);
        } break;
        case 0x0002:    /* aux1 */
        case 0x0004:    /* aux2 */
        case 0x0012: {  /* line */
            uint16_t l = wss_codec_inp(idx + 0);
            uint16_t r = wss_codec_inp(idx + 1);
            l = (l & 0x80) ? 0 : (31 - (l & 0x1f));
            r = (r & 0x80) ? 0 : (31 - (r & 0x1f));
            ret = ((l + r) >> 1);
        } break;
    }
    setsr(sr);
    return ret;
}

bool wss_init_mixer(rvdev_mix_t* out) {
    /* line volume is mode2 only */
    if (!wss.mode2) {
        return false;
    }

    wss_codec_outp(0x0C, wss_codec_inp(0x0C) | 0x40);
    out->ctrls = wss_mixer_ctrls;
    out->set = wss_mixer_set;
    out->get = wss_mixer_get;
    return true;
}


/* -------------------------------------------------------------------- */
/* pcm                                                                  */
/* -------------------------------------------------------------------- */

extern void wss_irq_mfp1_timera(void);
extern void wss_irq_mfp2_timera(void);

static volatile pcm_stream_t* streamtx;

void wss_irq(void) {
    pcm_stream_t* s = (pcm_stream_t*)streamtx;
    if (s) {
        volatile uint8_t* base = wss.base;
        uint8_t* buf = s->dst_buf;
        uint32_t mask = s->dst_mask;
        uint32_t rd = s->dst_rd;
        uint32_t wr = s->dst_wr;
        uint32_t bytes = 1UL << s->dst_shift;
        int16_t i = 16;

        do {
            uint8_t* data;
            uint16_t n;
            if ((base[WSS_REG_STATUS] & 0x02) == 0) {
                break;
            }
            if ((wr - rd) < bytes) {
                break;
            }
            data = &buf[rd & mask];
            n = (uint16_t)bytes;
            do {
                base[WSS_REG_PIO] = *data++;
            } while (--n);
            rd += bytes;
        } while (--i);
        s->dst_rd = rd;
    }
}

/* I8 low nibble: CFS2-0 | C2SL. xtal2 (16.9344MHz) */
static const uint16_t wss_rate_hz[8] =  { 5513U,  6615U, 11025U, 18900U, 22050U, 33075U, 37800U, 44100U };
static const uint8_t wss_rate_bits[8] = {  0x01,   0x0F,   0x03,   0x05,   0x07,   0x0D,   0x09,   0x0B };

static uint16_t wss_calc_rate(uint16_t hz, uint8_t* bits) {
    int16_t i, best = 0;
    uint16_t best_diff = 0xFFFF;

    /* don't drop 8kHz stuff down to 6.6kHz */
    if ((hz >= 8000) && (hz < 11025U)) {
        hz = 11025U;
    }
    for (i = 0; i < 8; i++) {
        uint16_t diff = (hz > wss_rate_hz[i]) ? (hz - wss_rate_hz[i]) : (wss_rate_hz[i] - hz);
        if (diff < best_diff) {
            best_diff = diff;
            best = i;
        }
    }
    *bits = wss_rate_bits[best];
    return wss_rate_hz[best];
}

static void wss_wait_init(void) {
    int16_t i;
    for (i = 0; i < 100; i++) {
        if ((wss.base[WSS_REG_INDEX] & 0x80) == 0) {
            break;
        }
        delayus(100);
    }
}

static void wss_wait_calibration(void) {
    int16_t i;
    for (i = 0; i < 1000; i++) {
        if ((wss_codec_inp(0x0B) & 0x20) == 0) {
            break;
        }
        delayus(100);
    }
}

static void pcmtx_stop(void) {
    uint16_t sr = setsr(0x2700);
    dprintf(("wss_pcmtx_stop\n"));
    timerA_Stop();    wss_codec_outp(0x09, wss_codec_inp(0x09) & ~0x01);
    setsr(sr);
}

static void pcmtx_start(void) {
    uint16_t sr = setsr(0x2700);
    dprintf(("wss_pcmtx_start\n"));
    wss_codec_outp(0x09, wss_codec_inp(0x09) | 0x01);    timerA_Start();
    setsr(sr);
}

static bool pcmtx_stream(pcm_stream_t* stream) {
    uint16_t sr = setsr(0x2700);
    dprintf(("wss_pcmtx_stream %08lx\n", (uint32_t)stream));

    streamtx = stream;
    if (stream) {
        uint8_t rate;
        uint8_t fmt;

        stream->dst_chunk = 1;
        if (stream->dst_fmt & RVPCM_FMT_16BIT) {
            stream->dst_fmt |= RVPCM_FMT_SIGNED;
            stream->dst_fmt |= RVPCM_FMT_INTEL;
            fmt = 0x40;
        } else {
            stream->dst_fmt &= ~RVPCM_FMT_SIGNED;
            fmt = 0x00;
        }
        if (stream->dst_fmt & RVPCM_FMT_STEREO) {
            fmt |= 0x10;
        }

        stream->dst_hz = wss_calc_rate(stream->dst_hz, &rate);
        timerA_Calc(stream->dst_hz >> 3);

        /* mode change: I8 format + rate, I9 pio playback */
        wss_wait_init();
        wss.base[WSS_REG_INDEX] = 0x40 | 0x08;
        wss.base[WSS_REG_DATA] = fmt | rate;
        wss_wait_init();
        wss.base[WSS_REG_INDEX] = 0x40 | 0x09;
        wss.base[WSS_REG_DATA] = 0x40;
        wss.base[WSS_REG_INDEX] = 0x00;
        wss_wait_init();
        wss_wait_calibration();
    }
    setsr(sr);
    return true;
}

static bool pcmtx_open(void) {
    dprintf(("wss_pcmtx_open\n"));
    return true;
}

static void pcmtx_close(void) {
    dprintf(("wss_pcmtx_close\n"));
}

bool wss_init_pcm(rvdev_pcmtx_t* out) {
    dprintf(("wss_pcmtx_init\n"));

    /* CS4231+ class card required for fifo */
    if (!wss.mode2) {
        return false;
    }

    out->open = pcmtx_open;
    out->close = pcmtx_close;
    out->stream = pcmtx_stream;
    out->start = pcmtx_start;
    out->stop = pcmtx_stop;

    /* unmute dac at 0dB */
    wss_codec_outp(0x06, 0x00);
    wss_codec_outp(0x07, 0x00);

    if (timerA_Init(wss_irq_mfp1_timera, wss_irq_mfp2_timera)) {
        out->flags |= RVPCM_FLAG_TIMERA;
    }
    return true;
}

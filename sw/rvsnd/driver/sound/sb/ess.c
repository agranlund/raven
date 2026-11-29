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

/*
 * config device ($800)
 *
 * Base+0h Read/write Configuration Register Address.
 * Base+1h Read/write Configuration Register Data.
 * Base+2h Read/write EEPROM Data register.
 * Base+3h Read/write EEPROM Command register.
 * Base+4h Read/write Reset EEPROM Address.
 * Base+5h Read/write Status register.
 * Base+6h Read-only Interrupt Status register.
 * Base+7h Read/write Interrupt Mask register
 *
 */


/* general control registers 0xAx, 0xBx */
/* general command registers 0xCx */

#define ESS_REG_RDBUF   0xA     /* input data from readbuffer for command/io */
#define ESS_REG_WRBUF   0xC     /* write data for command/io */
#define ESS_REG_STATUS  0xC     /* read: bit3: fifo half empty */
#define ESS_REG_RDSTAT  0xE     /* bit7: data available, resets irq request */
#define ESS_REG_PIO     0xF

static volatile uint8_t* ess_base;
static volatile uint8_t* ess_stat;
static volatile uint8_t* ess_pio;

#define ESS_WAIT_TIMEOUT    0xFFFFU

static bool ess_wrbuf_wait_ready(void) {
    uint16_t i = ESS_WAIT_TIMEOUT;
    while(i--) {
        if ((ess_base[ESS_REG_WRBUF] & (1<<7)) == 0) {
            return true;
        }
    }
    return false;
}

static bool ess_rdbuf_wait_ready(void) {
    uint16_t i = ESS_WAIT_TIMEOUT;
    while(i--) {
        if ((ess_base[ESS_REG_RDSTAT] & (1<<7)) != 0) {
            return true;
        }
    }
    return false;
}

static void ess_extcmd(uint8_t data) {
    ess_wrbuf_wait_ready();
    ess_base[ESS_REG_WRBUF] = data;
    ess_wrbuf_wait_ready();
}

static void ess_extreg_write(uint8_t reg, uint8_t data) {
    ess_wrbuf_wait_ready();
    ess_base[ESS_REG_WRBUF] = reg;
    ess_wrbuf_wait_ready();
    ess_base[ESS_REG_WRBUF] = data;
    ess_wrbuf_wait_ready();
}

static uint8_t ess_extreg_read(uint8_t reg) {
    ess_extreg_write(0xC0, reg);
    ess_rdbuf_wait_ready();
    return ess_base[ESS_REG_RDBUF];
}


/* -------------------------------------------------------------------- */
/* detect                                                               */
/* -------------------------------------------------------------------- */

bool ess_detect(ess_info_t* out, sb_info_t* sb) {
    memset((void*)out, 0, sizeof(ess_info_t));
    if (sb && sb->port) {
        uint8_t id[4];
        uint8_t save04 = bus->inp(sb->port + 0x04);
        bus->outp(sb->port + 0x04, 0x40);  delayus(1000);
        id[0] = bus->inp(sb->port + 0x05); delayus(1000);
        id[1] = bus->inp(sb->port + 0x05); delayus(1000);
        id[2] = bus->inp(sb->port + 0x05); delayus(1000);
        id[3] = bus->inp(sb->port + 0x05); delayus(1000);
        if ((id[0] == 0x18) && ((id[1] == 0x68) || (id[1] == 0x69))) {
            out->version = ((((uint16_t)id[0]) << 8) | id[1]);
            ess_base = sb->base;
            ess_stat = &ess_base[ESS_REG_RDSTAT];
            ess_pio  = &ess_base[ESS_REG_PIO];

            /* read irq configuration from card */
            if (true) {
                uint16_t irq = 0;

                /* C6: enable extended mode */
                ess_extcmd(0xC6);

                /* read irq setting from extended regs */
                switch(ess_extreg_read(0xB1) & 0x0f) {
                    case 0x00: irq =  2; break;
                    case 0x05: irq =  5; break;
                    case 0x0A: irq =  7; break;
                    case 0x0F: irq = 10; break;
                }

                /* C7: disable extended mode */
                ess_extcmd(0xC7);

                /* set sb irq */
                if (bus->irqmask & (1 << irq)) {
                    sb->irq = irq;
                }
            }

            /* todo: we should detect this.. */
            /*out->cfgbase = (volatile uint8_t*) (bus->iobase + 0x800);*/
            return true;
        }
        bus->outp(sb->port + 0x04, save04);
    }
    return false;
}


/* -------------------------------------------------------------------- */
/* mixer                                                                */
/* -------------------------------------------------------------------- */

static bool mixer_combine_midi_fm = true;   /* FM controls both Wavetable and OPL like a normal soundblaster */

static rvmixctrl_t mixer_ctrls[] = {
    { "Master", 0x0032, 4, RVMIX_XBIOS_MASTER   },  /* master volume        default: 8 */
    { "PCM",    0x0014, 4, RVMIX_XBIOS_PCM      },  /* dac playback volume  default: 8 */
    { "FM",     0x0036, 4, RVMIX_XBIOS_FM       },  /* fm volume            default: 8 */
    { "Mic",    0x001A, 4, RVMIX_XBIOS_MIC      },  /* mic mix volume       default: 0 */
    { "Line",   0x003E, 4, RVMIX_XBIOS_LINE     },  /* line volume          default: 0 */
    { "CD",     0x0038, 4, RVMIX_XBIOS_CD       },  /* aux1 volume          default: 0 */ 
    { "Aux",    0x003A, 4, RVMIX_XBIOS_AUX      },  /* aux2 volume (midi)   default: 0 */
    { "Beeper", 0x003C, 3, 0                    },  /* pc speaker volume    default: 8 */
    { 0,        0,      0, 0,                   }
};

static void mixer_set(uint16_t idx, uint16_t data) {
    uint16_t sr = setsr(0x2700);
    switch (idx) {
        case 0x0014:    /* ess: voice       */
        case 0x001A:    /* ess: mic         */
        case 0x0032:    /* ess: master      */
        case 0x0036:    /* ess: fm          */
        case 0x0038:    /* ess: cd          */
        case 0x003A:    /* ess: aux2        */
        case 0x003E: {  /* ess: line        */
            data = min(data, 15);
            if (mixer_combine_midi_fm && ((idx == 0x36) || (idx == 0x3A))) {
                sb_mixer_outp(0x36, (data | (data << 4)));
                sb_mixer_outp(0x3A, (data | (data << 4)));
            } else {
                sb_mixer_outp(idx, (data | (data << 4)));
            }
        } break;
        case 0x003C: {  /* ess: pc speaker  */
            sb_mixer_outp(idx, min(data, 7));
        } break;
    }
    setsr(sr);
}

static uint16_t mixer_get(uint16_t idx) {
    uint16_t ret = 0;
    uint16_t sr = setsr(0x2700);
    switch (idx) {
        case 0x0014:    /* ess: voice       */
        case 0x001A:    /* ess: mic         */
        case 0x0032:    /* ess: master      */
        case 0x0036:    /* ess: fm          */
        case 0x0038:    /* ess: cd          */
        case 0x003A:    /* ess: aux2        */
        case 0x003E: {  /* ess: line        */
            uint8_t d = sb_mixer_inp(idx);
            ret = (((d & 0xf) + ((d >> 4) & 0xf)) >> 1);
        } break;
        case 0x003C: {  /* ess: pc speaker  */
            ret = (sb_mixer_inp(idx) & 3);
        } break;
    }
    setsr(sr);
    return ret;
}

bool ess_init_mixer(rvdev_mix_t* out, bool midivol_auxb) {
    out->ctrls = mixer_ctrls;
    out->set = mixer_set;
    out->get = mixer_get;

    /* match volume of aux2 with same as fm */
    sb_mixer_outp(0x3A, sb_mixer_inp(0x36));

    /* bind xbios aux to fm */
    mixer_combine_midi_fm = !midivol_auxb;
    if (mixer_combine_midi_fm) {
        mixer_ctrls[6].flags = mixer_ctrls[2].flags;
        memcpy((void*)&mixer_ctrls[6], (void*)&mixer_ctrls[7], sizeof(rvmixctrl_t));
        memset((void*)&mixer_ctrls[7], 0, sizeof(rvmixctrl_t));
    }

    return true;
}

/* -------------------------------------------------------------------- */
/* pcm                                                                  */
/* -------------------------------------------------------------------- */

static pcm_stream_t* streamtx;

static uint16_t ess_calculate_samplerate(uint16_t freq, uint8_t* rate_divisor, uint8_t* filter_divisor) {
    uint8_t fastclock = (freq > 22222U) ? 0x80 : 0x00;
    uint32_t clock = fastclock ? 795500UL : 397700UL;
    uint8_t divis = (uint8_t) clamp((clock / max(freq, 1U)), 1U, 127U);
    uint16_t realfreq = clock / divis;

    if (rate_divisor) {
        *rate_divisor = fastclock | ((uint8_t)(128 - divis));
    }

    if (filter_divisor) {
        uint32_t fclk = (uint32_t)freq;
        fclk = max(1UL, ((fclk * 80) / 200) * 82);
        fclk = min(255UL, (7160000UL / fclk));
        *filter_divisor = (uint8_t)(256 - (uint8_t)fclk);
    }

    return realfreq;
}

static int16_t irq_attached = 0;

static void ess_irq(void) {
    int16_t i, blk;
    uint32_t rd;
    pcm_stream_t* s = streamtx;
    volatile uint8_t* pio = ess_pio;
    volatile uint8_t* status = &ess_base[ESS_REG_STATUS];

    /* clear ess irq first, so a half-empty edge during the fill raises a new one */
    i = *ess_stat;

    /* irq is edge triggered: fill until fifo is no longer half empty, max 2 blocks */
    blk = 2;
    while (blk && (*status & (1<<3))) {
        rd = s->dst_rd;
        i = (128>>2);
        if ((s->dst_wr - rd) >= 128) {
            uint8_t* data = &s->dst_buf[rd & s->dst_mask];
            do {
                *pio = *data++;
                *pio = *data++;
                *pio = *data++;
                *pio = *data++;
            } while (--i);
            s->dst_rd = rd + 128;
        } else {
            uint8_t v = 0x00;
            do {
                *pio = v;
                *pio = v;
                *pio = v;
                *pio = v;
            } while (--i);
        }
        blk--;
    }
}

static void irq_attach(void) {
    uint16_t sr = setsr(0x2700);
    if (!irq_attached) {
        uint8_t d = *ess_stat;              /* clear ess irq */
        bus->irq_attach(sb.irq, ess_irq);   /* attach isa interrupt */
        d = *ess_stat;                      /* clear ess irq */
        irq_attached = true;
    }
    setsr(sr);
}

static void irq_detach(void) {
    uint16_t sr = setsr(0x2700);
    if (irq_attached) {
        uint8_t d = *ess_stat;              /* clear ess irq */
        bus->irq_remove(sb.irq, ess_irq);   /* detach isa interrupt */
        d = *ess_stat;                      /* clear ess irq */
        irq_attached = false;
    }
    setsr(sr);
}

static const uint8_t pcmtx_initseqs[8 * 8] = {
    0xB6, 0x80, 0xB7, 0x51, 0xB7, 0xD0, 0x02, 0x00, /* mono,  8bit, unsigned */
    0xB6, 0x80, 0xB7, 0x51, 0xB7, 0xD4, 0x02, 0x00, /* mono, 16bit, unsigned */
    0xB6, 0x80, 0xB7, 0x51, 0xB7, 0x98, 0x01, 0x00, /* ster,  8bit, unsigned */
    0xB6, 0x80, 0xB7, 0x51, 0xB7, 0x9C, 0x01, 0x00, /* ster, 16bit, unsigned */
    0xB6, 0x00, 0xB7, 0x71, 0xB7, 0xF0, 0x02, 0x00, /* mono,  8bit, signed */
    0xB6, 0x00, 0xB7, 0x71, 0xB7, 0xF4, 0x02, 0x00, /* mono, 16bit, signed */
    0xB6, 0x00, 0xB7, 0x71, 0xB7, 0xB8, 0x01, 0x00, /* ster,  8bit, signed */
    0xB6, 0x00, 0xB7, 0x71, 0xB7, 0xBC, 0x01, 0x00, /* ster, 16bit, signed */
};

static const uint8_t* pcmtx_initseq = pcmtx_initseqs;

static void pcmtx_initdac(void) {
    ess_extreg_write(pcmtx_initseq[0], pcmtx_initseq[1]);
    ess_extreg_write(pcmtx_initseq[2], pcmtx_initseq[3]);
    ess_extreg_write(pcmtx_initseq[4], pcmtx_initseq[5]);
}

static void pcmtx_stop(void) {
    uint8_t d;
    uint16_t sr = setsr(0x2700);
    dprintf(("ess_pcmtx_stop\n"));

    /* disable dma/fifo */
    d = ess_extreg_read(0xB8);
    ess_extreg_write(0xB8, d & ~(1 << 0));

    setsr(sr);
}

static void pcmtx_start(void) {
    int16_t i;
    uint8_t d;
    uint16_t sr = setsr(0x2700);
    dprintf(("ess_pcmtx_start\n"));

    /* clear fifo */
    ess_base[0x6] = 0x02;
    d = ess_base[0x6];
    ess_base[0x6] = 0x00;

    /* B6,B7: reinit dac so it starts on a sample boundary */
    pcmtx_initdac();

    /* enable dma/fifo */
    d = ess_extreg_read(0xB8);
    ess_extreg_write(0xB8, d | (1 << 0));

    /* wait for fifo ready to accept writes */
    i = 16;
    while (i-- && !(ess_extreg_read(0xB8) & (1 << 0))) {
    }

    /* prime fifo */
    i = 256;
    while (i--) {
        *ess_pio = 0x00;
    }

    /* clear ess irq */
    d = *ess_stat;
    setsr(sr);
}

static bool pcmtx_stream(pcm_stream_t* stream) {
    uint16_t sr = setsr(0x2700);
    dprintf(("ess_pcmtx_stream %08lx\n", (uint32_t)stream));

    streamtx = stream;
    if (stream) {
        uint8_t rate_divider, filter_divider, d;

        stream->dst_chunk = 128;
        stream->dst_fmt |= RVPCM_FMT_SIGNED;
        stream->dst_fmt |= RVPCM_FMT_INTEL;
        stream->dst_hz = ess_calculate_samplerate(stream->dst_hz, &rate_divider, &filter_divider);
        pcmtx_initseq = &pcmtx_initseqs[(stream->dst_fmt & 7) * 8];

        /* C6: enable extended */
        ess_extcmd(0xC6);

        /* B8: direction */
        ess_extreg_write(0xB8, 0x00 | (1<<2));   /* continous dma */

        /* A8: stereo setting */
        d = ess_extreg_read(0xA8);
        ess_extreg_write(0xA8, (d & 0xFC) | pcmtx_initseq[6]);

        /* A1: sample rate */
        ess_extreg_write(0xA1, rate_divider);

        /* A2: filter clock divider*/
        ess_extreg_write(0xA2, filter_divider);

        /* A4,A5: transfer count reload */
        /* no need in continous mode */

        /* B6,B7: playback mode */
        pcmtx_initdac();

        /* B1: irq */
        ess_extreg_write(0xB1, 0x00 | (1<<5)); /* bit5:1 = fifo half-empty irq */

        /* B2: drq */
        ess_extreg_write(0xB2, 0x00);  /* bit6:0 = pio */

        /* D1: connect DAC -> mixer */
        ess_extcmd(0xD1);

        irq_attach();
    }
    else
    {
        irq_detach();
    }

    setsr(sr);
    return true;
}

static bool pcmtx_open(void) {
    dprintf(("ess_pcmtx_open\n"));
    return true;
}

static void pcmtx_close(void) {
    dprintf(("ess_pcmtx_close\n"));
}

bool ess_init_pcm(rvdev_pcmtx_t* out) {
    dprintf(("ess_pcmtx_init\n"));

    /* we require isa interrupts */
    if (sb.irq == 0) {
        dprintf((" failed: no irq"));
        return false;
    }

    out->open = pcmtx_open;
    out->close = pcmtx_close;
    out->stream = pcmtx_stream;
    out->start = pcmtx_start;
    out->stop = pcmtx_stop;
    return true;
}

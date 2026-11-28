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

/* voice registers */
#define	SET_CONTROL			0x00
#define	SET_FREQUENCY		0x01
#define	SET_START_HIGH		0x02
#define	SET_START_LOW		0x03
#define	SET_END_HIGH		0x04
#define	SET_END_LOW			0x05
#define	SET_VOLUME_RATE		0x06
#define	SET_VOLUME_START	0x07
#define	SET_VOLUME_END		0x08
#define	SET_VOLUME			0x09
#define	SET_ACC_HIGH		0x0a
#define	SET_ACC_LOW			0x0b
#define	SET_BALANCE			0x0c
#define	SET_VOLUME_CONTROL 	0x0d
#define	SET_VOICES			0x0e

#define	GET_CONTROL			0x80
#define	GET_FREQUENCY		0x81
#define	GET_START_HIGH		0x82
#define	GET_START_LOW		0x83
#define	GET_END_HIGH		0x84
#define	GET_END_LOW			0x85
#define	GET_VOLUME_RATE		0x86
#define	GET_VOLUME_START	0x87
#define	GET_VOLUME_END		0x88
#define	GET_VOLUME			0x89
#define	GET_ACC_HIGH		0x8a
#define	GET_ACC_LOW			0x8b
#define	GET_BALANCE			0x8c
#define	GET_VOLUME_CONTROL 	0x8d
#define	GET_VOICES			0x8e
#define	GET_IRQV			0x8f

/* interwave enhanced mode */
#define	SET_MODE_SELECT		0x15
#define	GET_MODE_SELECT		0x95

/* ($0,$80) Voice control register */
#define VC_STOPPED		    0x01		/* voice has stopped */
#define VC_STOP			    0x02		/* stop voice */
#define VC_DATA_TYPE		0x04		/* 0=8 bit,1=16 bit */
#define VC_LOOP_ENABLE		0x08		/* 1=enable */
#define VC_BI_LOOP			0x10		/* 1=bi directional looping */
#define VC_WAVE_IRQ			0x20		/* 1=enable voice's wave irq */
#define VC_DIRECT			0x40		/* 0=increasing,1=decreasing */
#define VC_IRQ_PENDING		0x80		/* 1=wavetable irq pending */

/* ($15,$95) Voice mode select register */
#define VMS_DEACTIVATE		0x02		/* 1=voice inactive */

#define swap16(x)   ((((x)>>8)&0xff) | (((x)&0xff)<<8))
#define GUS_VOICE   *((volatile uint8_t*)gus.voice_select)
#define GUS_REG     *((volatile uint8_t*)gus.reg_select)
#define GUS_DATA8   *((volatile uint8_t*)gus.data8)
#define GUS_DATA16  *((volatile uint16_t*)gus.data16)

#define voice_rreg8(x,d)    { *gus.reg_select = (x); d = *gus.data8; }
#define voice_rreg16(x,d)   { *gus.reg_select = (x); d = *gus.data16; d = swap16(d); }
#define voice_wreg8(x,d)    { *gus.reg_select = (x); *gus.data8 = (d); }
#define voice_wreg16(x,d)   { *gus.reg_select = (x); *gus.data16 = swap16((d)); }


static uint16_t _gf1_volumes[256] = {
 0x0000,
 0xf07f, 0xf08f, 0x0098, 0xf09f, 0x00a4, 0x00a8, 0x00ac, 0xf0af, 0x00b2,
 0x00b4, 0x00b6, 0x00b8, 0x00ba, 0x00bc, 0x00be, 0xf0bf, 0x00c1, 0x00c2,
 0x00c3, 0x00c4, 0x00c5, 0x00c6, 0x00c7, 0x00c8, 0x00c9, 0x00ca, 0x00cb,
 0x00cc, 0x00cd, 0x00ce, 0x00cf, 0xf0cf, 0x80d0, 0x00d1, 0x80d1, 0x00d2,
 0x80d2, 0x00d3, 0x80d3, 0x00d4, 0x80d4, 0x00d5, 0x80d5, 0x00d6, 0x80d6,
 0x00d7, 0x80d7, 0x00d8, 0x80d8, 0x00d9, 0x80d9, 0x00da, 0x80da, 0x00db,
 0x80db, 0x00dc, 0x80dc, 0x00dd, 0x80dd, 0x00de, 0x80de, 0x00df, 0x80df,
 0xf0df, 0x40e0, 0x80e0, 0xc0e0, 0x00e1, 0x40e1, 0x80e1, 0xc0e1, 0x00e2,
 0x40e2, 0x80e2, 0xc0e2, 0x00e3, 0x40e3, 0x80e3, 0xc0e3, 0x00e4, 0x40e4,
 0x80e4, 0xc0e4, 0x00e5, 0x40e5, 0x80e5, 0xc0e5, 0x00e6, 0x40e6, 0x80e6,
 0xc0e6, 0x00e7, 0x40e7, 0x80e7, 0xc0e7, 0x00e8, 0x40e8, 0x80e8, 0xc0e8,
 0x00e9, 0x40e9, 0x80e9, 0xc0e9, 0x00ea, 0x40ea, 0x80ea, 0xc0ea, 0x00eb,
 0x40eb, 0x80eb, 0xc0eb, 0x00ec, 0x40ec, 0x80ec, 0xc0ec, 0x00ed, 0x40ed,
 0x80ed, 0xc0ed, 0x00ee, 0x40ee, 0x80ee, 0xc0ee, 0x00ef, 0x40ef, 0x80ef,
 0xc0ef, 0xf0ef, 0x20f0, 0x40f0, 0x60f0, 0x80f0, 0xa0f0, 0xc0f0, 0xe0f0,
 0x00f1, 0x20f1, 0x40f1, 0x60f1, 0x80f1, 0xa0f1, 0xc0f1, 0xe0f1, 0x00f2,
 0x20f2, 0x40f2, 0x60f2, 0x80f2, 0xa0f2, 0xc0f2, 0xe0f2, 0x00f3, 0x20f3,
 0x40f3, 0x60f3, 0x80f3, 0xa0f3, 0xc0f3, 0xe0f3, 0x00f4, 0x20f4, 0x40f4,
 0x60f4, 0x80f4, 0xa0f4, 0xc0f4, 0xe0f4, 0x00f5, 0x20f5, 0x40f5, 0x60f5,
 0x80f5, 0xa0f5, 0xc0f5, 0xe0f5, 0x00f6, 0x20f6, 0x40f6, 0x60f6, 0x80f6,
 0xa0f6, 0xc0f6, 0xe0f6, 0x00f7, 0x20f7, 0x40f7, 0x60f7, 0x80f7, 0xa0f7,
 0xc0f7, 0xe0f7, 0x00f8, 0x20f8, 0x40f8, 0x60f8, 0x80f8, 0xa0f8, 0xc0f8,
 0xe0f8, 0x00f9, 0x20f9, 0x40f9, 0x60f9, 0x80f9, 0xa0f9, 0xc0f9, 0xe0f9,
 0x00fa, 0x20fa, 0x40fa, 0x60fa, 0x80fa, 0xa0fa, 0xc0fa, 0xe0fa, 0x00fb,
 0x20fb, 0x40fb, 0x60fb, 0x80fb, 0xa0fb, 0xc0fb, 0xe0fb, 0x00fc, 0x20fc,
 0x40fc, 0x60fc, 0x80fc, 0xa0fc, 0xc0fc, 0xe0fc, 0x00fd, 0x20fd, 0x40fd,
 0x60fd, 0x80fd, 0xa0fd, 0xc0fd, 0xe0fd, 0x00fe, 0x20fe, 0x40fe, 0x60fe,
 0x80fe, 0xa0fe, 0xc0fe, 0xe0fe, 0x00ff, 0x20ff, 0x40ff, 0x60ff, 0x80ff,
 0xa0ff, 0xc0ff, 0xe0ff
};

static bool voice_valid(int8_t id) {
    return ((id >= 0) && (id < gus.max_voices));
}

static bool voice_used(int8_t id) {
    return (gus.used_voices & (1UL << id)) ? true : false;
}

void voice_freq(int8_t id, uint16_t hz) {
    uint16_t sr;
    uint16_t fc;
    uint16_t div = 44100U; /* todo: depends on gus.max_voices */
    uint32_t hzl = (uint32_t)hz;
    fc = (uint16_t)(((hzl << 9)+(div>>1))/div);
    fc <<= 1;
    sr = setsr(0x2700);
    GUS_VOICE = id;
    GUS_REG = SET_FREQUENCY;
    GUS_DATA16 = swap16(fc);
    setsr(sr);
}

void voice_volume(int8_t id, uint16_t volume, uint8_t balance) {
    uint16_t sr;
    volume = min(volume, 255);
    volume = _gf1_volumes[volume];
    sr = setsr(0x2700);
    GUS_VOICE = id;
    GUS_REG = SET_VOLUME;
    GUS_DATA16 = volume;
    GUS_REG = SET_BALANCE;
    GUS_DATA8 = balance;
    setsr(sr);
}

uint32_t voice_pos(int8_t id) {
    uint32_t acc;
    uint8_t mode;
    uint16_t lo, hi;
    uint16_t sr = setsr(0x2700);
    GUS_VOICE = id;

    while (1) {
        uint16_t hi2;
        GUS_REG = GET_ACC_HIGH;
        hi = GUS_DATA16;
        GUS_REG = GET_ACC_LOW;
        lo = GUS_DATA16;
        GUS_REG = GET_ACC_HIGH;
        hi2 = GUS_DATA16;
        if (hi2 == hi) {
            break;
        }
    }

    GUS_REG = GET_CONTROL;
    mode = GUS_DATA8;
    setsr(sr);

    lo = swap16(lo);
    hi = swap16(hi);

    lo = ((hi & 0x01ff) << 7) | ((lo >> 9) & 0x007f);
    hi = (hi >> 9);

    acc = hi;
    acc <<= 16;
    acc |= lo;

    if (mode & VC_DATA_TYPE) {
        if (gus.amd) {
            acc <<= 1;
        } else {
            uint32_t bit_19_20 = acc & 0xc0000UL;
            acc <<= 1;
            acc &= 0x3ffffUL;
            acc |= bit_19_20;
        }
    }
   
    acc &= 0xfffffUL;
    return acc;
}


static void voice_activate(bool active) {
    if (gus.amd) {
        uint8_t d;
        GUS_REG = GET_MODE_SELECT;
        d = GUS_DATA8;
        GUS_REG = SET_MODE_SELECT;
        if (active) {
            GUS_DATA8 = d & ~VMS_DEACTIVATE;
        } else {
            GUS_DATA8 = d | VMS_DEACTIVATE;
        }
    }
}

void voice_stop(int8_t id) {
    uint8_t d;
    uint16_t sr = setsr(0x2700);
    GUS_VOICE = id;
    GUS_REG = GET_CONTROL;
    d = GUS_DATA8;
    d &= ~VC_WAVE_IRQ;
    d |= (VC_STOP|VC_STOPPED);
    GUS_REG = SET_CONTROL;
    GUS_DATA8 = d;
    gus.delay();
    GUS_DATA8 = d;
    voice_activate(false);
    setsr(sr);
}


/* Make GF1 address for direct chip i/o. */
#define	ADDR_HIGH(x) ((uint16_t)((uint16_t)((x>>7L)&0x1fffL)))
#define	ADDR_LOW(x)  ((uint16_t)((uint16_t)((x&0x7fL)<<9L)))

static uint32_t convert_dma16_addr(uint32_t addr) {
    uint32_t ret;
    if (gus.amd) {
        ret = (addr >> 1);
    } else {
        ret  = addr >> 1;               /* convert to dma16 translated address */
        ret &= 0x0001ffffL;             /* zero bit 17 */
        ret |= (addr & 0x000c0000L);    /* reset bits 18 and 19 */
    }
    return ret;
}

void voice_start(int8_t id, uint8_t mode, uint32_t start, uint32_t end) {
    uint16_t sr, lo, hi;

    if (mode & VC_DATA_TYPE) {
        start = convert_dma16_addr(start);
        end = convert_dma16_addr(end);
    }

    sr = setsr(0x2700);

    GUS_VOICE = id;
    lo = ADDR_LOW(start);
    GUS_REG = SET_ACC_LOW;
    lo = swap16(lo);
    GUS_DATA16 = lo;
    hi = ADDR_HIGH(start);
    GUS_REG = SET_ACC_HIGH;
    hi = swap16(hi);
    GUS_DATA16 = hi;

    GUS_REG = SET_START_HIGH;
    GUS_DATA16 = hi;
    GUS_REG = SET_START_LOW;
    GUS_DATA16 = lo;

    hi = ADDR_HIGH(end);
    GUS_REG = SET_END_HIGH;
    hi = swap16(hi);
    GUS_DATA16 = hi;
    lo = ADDR_LOW(end);
    GUS_REG = SET_END_LOW;
    lo = swap16(lo);
    GUS_DATA16 = lo;

    GUS_REG = SET_CONTROL;
    mode &= ~(VC_STOPPED | VC_STOP);
    GUS_DATA8 = mode;
    gus.delay();
    GUS_DATA8 = mode;

    voice_activate(true);

    setsr(sr);
}

int8_t voice_alloc(int8_t id) {
    uint16_t sr = setsr(0x2700);
    if (!voice_valid(id)) {
        for (id = 0; id < gus.max_voices; id++) {
            if (!voice_used(id)) {
                gus.used_voices |= (1UL << id);
                setsr(sr);
                return id;
            }
        }
    }
    if (!voice_valid(id) || voice_used(id)) {
        setsr(sr);
        return -1;
    }
    gus.used_voices |= (1UL << id);
    setsr(sr);
    return id;
}

void voice_free(int8_t id) {
    uint16_t sr = setsr(0x2700);
    if (voice_valid(id) && voice_used(id)) {
        voice_stop(id);
        gus.used_voices &= ~(1UL << id);        
    }
    setsr(sr);
}

void voice_init(void) {
    int8_t id;

    gus.max_voices = 14;
    gus.used_voices = 0;

    GUS_REG = SET_VOICES;
    GUS_DATA8 = (0xC0 | (gus.max_voices - 1));

    for (id = 0; id < gus.max_voices; id++) {
        GUS_VOICE = id;
        GUS_REG = SET_CONTROL;
        GUS_DATA8 = VC_STOP|VC_STOPPED;
        GUS_REG = SET_VOLUME_CONTROL;
        GUS_DATA8 = VC_STOP|VC_STOPPED;
        gus.delay();

        voice_activate(false);
        
        GUS_REG = SET_FREQUENCY;
        GUS_DATA16 = swap16(0x400);
        GUS_REG = SET_START_HIGH;
        GUS_DATA16 = 0;
        GUS_REG = SET_START_LOW;
        GUS_DATA16 = 0;
        GUS_REG = SET_END_HIGH;
        GUS_DATA16 = 0;
        GUS_REG = SET_END_LOW;
        GUS_DATA16 = 0;
        GUS_REG = SET_VOLUME_RATE;
        GUS_DATA8 = 0x01;
        GUS_REG = SET_VOLUME_START;
        GUS_DATA8 = 0x10;
        GUS_REG = SET_VOLUME_END;
        GUS_DATA8 = 0xe0;
        GUS_REG = SET_VOLUME;
        GUS_DATA16 = 0;
        GUS_REG = SET_ACC_HIGH;
        GUS_DATA16 = 0;
        GUS_REG = SET_ACC_LOW;
        GUS_DATA16 = 0;
        GUS_REG = SET_BALANCE;
        GUS_DATA8 = 0x07;
    }
}





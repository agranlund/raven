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

#ifndef _GUSDRIVER_H_
#define _GUSDRIVER_H_

#include "driver.h"

extern isa_t* bus;

typedef struct
{
    uint32_t total;
    uint32_t size[4];
    uint16_t cfg;
} gusraminfo_t;

typedef struct {
    uint16_t port;
    uint16_t p2xr;  /* 2xx      */
    uint16_t p3xr;  /* 3xx      */
    uint16_t pcod;  /* codec    */

    uint8_t  amd;
    gusraminfo_t ram_gf1;
    gusraminfo_t ram_amd;

    uint32_t    used_voices;
    uint8_t     max_voices;
    uint16_t    vol_gf1;

    volatile uint8_t*   voice_select;
    volatile uint8_t*   reg_select;
    volatile uint8_t*   data8;
    volatile uint16_t*  data16;
    volatile uint8_t*   dram;
    void (*delay)(void);

} gusinfo_t;

extern gusinfo_t gus;

extern bool     gus_detect(uint16_t port);
extern void     gus_init(void);
extern bool     gus_create_mixer(rvdev_mix_t* out);
extern bool     gus_create_pcm(rvdev_pcmtx_t* out);

/* -------------------------------------------------------------------- */
extern void     voice_init(void);


/* -------------------------------------------------------------------- */
static uint8_t gus_p3xr_rd(uint8_t reg) {
    bus->outp(gus.p3xr + 3, reg);
    return bus->inp(gus.p3xr + 5);
}

static uint16_t gus_p3xr_rdw(uint8_t reg) {
    bus->outp(gus.p3xr + 3, reg);
    return bus->inpw(gus.p3xr + 4);
}

static void gus_p3xr_wr(uint8_t reg, uint8_t data) {
    bus->outp(gus.p3xr + 3, reg);
    bus->outp(gus.p3xr + 5, data);
}

static void gus_p3xr_wrw(uint8_t reg, uint16_t data) {
    bus->outp( gus.p3xr + 3, reg);
    bus->outpw(gus.p3xr + 4, data);
}

static uint8_t gus_ram_rd(uint32_t addr) {
    uint8_t  a8  = (addr >> 16) & 0xff;
    uint16_t a16 = (addr & 0xffffU);
    bus->outp( gus.p3xr + 3, 0x43);
    bus->outpw(gus.p3xr + 4, a16);
    bus->outp( gus.p3xr + 3, 0x44);
    bus->outp( gus.p3xr + 5, a8);
    return bus->inp(gus.p3xr + 7);
}

static void gus_ram_wr(uint32_t addr, uint8_t data) {
    uint8_t  a8  = (addr >> 16) & 0xff;
    uint16_t a16 = (addr & 0xffffU);
    bus->outp( gus.p3xr + 3, 0x43);
    bus->outpw(gus.p3xr + 4, a16);
    bus->outp( gus.p3xr + 3, 0x44);
    bus->outp( gus.p3xr + 5, a8);
    bus->outp( gus.p3xr + 7, data);
}

#endif /* _GUSDRIVER_H_ */

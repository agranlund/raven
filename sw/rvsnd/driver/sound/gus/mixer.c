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

/* -------------------------------------------------------------------- */
static rvmixctrl_t mixer_gf1_ctrls[] = {
    { "Voice",  0x0002, 4, RVMIX_XBIOS_PCM      },
    { 0,        0,      0, 0                    }
};

static void mixer_gf1_set(uint16_t idx, uint16_t data) {
    switch (idx) {
        case 0x0002: {
            gus.vol_gf1 = min(data, 15U);
        } break;
    }
    (void)idx; (void)data;
}

static uint16_t mixer_gf1_get(uint16_t idx) {
    uint16_t v = 0;
    switch (idx) {
        case 0x0002: {
            v = gus.vol_gf1;
        } break;
    }
    return v;
}

/* -------------------------------------------------------------------- */

/*
 hacks galore:
 gus attenuation goes from 0 to about twice the -db compared to soundblaster
 se we only using 4 of the 5 bits to end up with a roughly equivalent range.
 Better would be if we exposed db ranges instead of bitdepths.
*/

static rvmixctrl_t mixer_amd_ctrls[] = {
    { "Master", 0x0019, 4, RVMIX_XBIOS_MASTER   },  /* gus: line-out attenuation    */
    { "Voice",  0x0002, 4, RVMIX_XBIOS_PCM      },  /* gus: synth/aux1 gain         */
    { "Line",   0x0012, 4, RVMIX_XBIOS_LINE     },  /* gus: line-in gain            */
    { "Mic",    0x0016, 4, RVMIX_XBIOS_MIC      },  /* gus: mic gain                */
    { "Aux2",   0x0004, 4, RVMIX_XBIOS_AUX      },  /* gus: aux2 gain               */
    { 0,        0,      0, 0                    }
};

/*
    bit7 = mute
 0, 1    adc                     4bit    000x0000
 2, 3    aux1 / synth gain       5bit    1xx01000    gain    +12db to -34.5db
 4, 5    aux2 gain               5bit    1xx01000
 6, 7    dac                     6bit    1x000000    atten   0db to -94.5db
12,13    line-in                 5bit    1xx00000    gain    +12db to -34.5db
16,17    mic                     5bit    1x010000    gain    +12db to -34.5db
19,1B    line-out                5bit    1xx00000    atten   0db to -46.5db
1A       mono in/out             4bit    000x0000    atten   0db to -45db
*/

/* get rid of the +12db part to avoid risks of clipping synth playback */
#define GUS_GAIN_REDUCE (1 << 3)

static void mixer_amd_outp(uint8_t _r, uint8_t _d)  {
    uint8_t r1 = _r + 0;
    uint8_t r2 = _r + ((_r == 0x19) ? 2 : 1);
    uint16_t sr = setsr(0x2700);
    uint8_t b = bus->inp(gus.pcod + 0) & 0xe0;
    bus->outp(gus.pcod+0, b | r1);  /* left  */
    bus->outp(gus.pcod+1, _d);
    bus->outp(gus.pcod+0, b | r2);  /* right */
    bus->outp(gus.pcod+1, _d);
    setsr(sr);
}

static uint8_t mixer_amd_inp(uint8_t _r, uint8_t mask) {
    uint8_t vl, vr;
    uint8_t r1 = _r + 0;
    uint8_t r2 = _r + ((_r == 0x19) ? 2 : 1);
    uint16_t sr = setsr(0x2700);
    uint8_t b = bus->inp(gus.pcod + 0) & 0xe0;
    bus->outp(gus.pcod+0, b | r1);  /* left  */
    vl = bus->inp(gus.pcod+1);
    bus->outp(gus.pcod+0, b | r2);  /* right */
    vr = bus->inp(gus.pcod+1);
    setsr(sr);
    vl = ((vl & 0x80) ? mask : (vl & mask));
    vr = ((vr & 0x80) ? mask : (vr & mask));
    return ((vl + vr) >> 1);
}

static void mixer_amd_set(uint16_t idx, uint16_t data) {
    switch (idx) {
        case 0x0002: {
            uint8_t v = (0x0f - min(data, 0x0f));
            uint8_t m = (v == 0x0f) ? 0x80 : 0;
            v = min(0x1f, (v + GUS_GAIN_REDUCE));
            mixer_amd_outp(idx, (v | m));
        } break;

        default: {
            uint8_t v = (0x0f - min(data, 0x0f));
            uint8_t m = (v == 0x0f) ? 0x80 : 0;
            mixer_amd_outp(idx, (v | m));
        } break;
    }
}

static uint16_t mixer_amd_get(uint16_t idx) {
    switch (idx) {
        case 0x0002: {
            uint8_t v = mixer_amd_inp(idx, 0x1f);
            v = (v > GUS_GAIN_REDUCE) ? (v - GUS_GAIN_REDUCE) : 0;
            return (0x0f - min(0x0f, v));
        }
        default: {
            return (0x0f - min(0x0f, mixer_amd_inp(idx, 0x0f)));
        }
    }
}

/* -------------------------------------------------------------------- */
bool gus_create_mixer(rvdev_mix_t* out) {
    if (gus.amd) {
        out->ctrls = mixer_amd_ctrls;
        out->set = mixer_amd_set;
        out->get = mixer_amd_get;
    } else {
        out->ctrls = mixer_gf1_ctrls;
        out->set = mixer_gf1_set;
        out->get = mixer_gf1_get;
    }
    return (out->ctrls) ? true : false;
}

/*-------------------------------------------------------------------------------
 * rvsnd : isa soundblaster driver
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

#include "driver.h"
#include "isa/isa.h"
#include "sb.h"

/* -------------------------------------------------------------------- */
/* mfp timerA                                                           */
/* -------------------------------------------------------------------- */

typedef struct
{
    uint32_t base;
    uint32_t clock;
    uint8_t  ctrl;
    uint8_t  data;
    uint32_t func;

    uint32_t func_old;
    uint8_t  ctrl_old;
    uint8_t  data_old;
    uint8_t  enab_old;
    uint8_t  mask_old;

} mfp_t;

static mfp_t mfp;


bool timerA_Init(void (*func_mfp1)(void), void (*func_mfp2)(void)) {
    bool primary;
    if (rvsnd->getcookie("RAVN", 0)) {
        /* timerA on secondary MFP */
        mfp.base = 0xA0000A00UL;
        mfp.clock = 2000000UL;
        mfp.func = (uint32_t)func_mfp2;
        primary = false;
    } else {
        /* timerA on primary MPF */
        mfp.base = 0xfffa00UL;
        mfp.clock = 2457600UL;
        mfp.func = (uint32_t)func_mfp1;
        primary = true;
    }
    mfp.func_old = 0;
    return primary;
}

uint16_t timerA_Calc(uint16_t hz) {
    int16_t i,j;
    uint16_t best_hz = 0; uint8_t best_ctrl = 1; uint8_t best_data = 1;
	const uint16_t mfp_dividers[7] = {4, 10, 16, 50, 64, 100, 200};
    uint32_t best_diff = 0xFFFFFFUL;
    for (i=7; i!=0; i--) {
		uint32_t val0 = mfp.clock / mfp_dividers[i-1];
		for (j=1; j<256; j++) {
			uint32_t val = val0 / j;
			uint32_t diff = (hz > val) ? (hz - val) : (val - hz);
			if (diff < best_diff) {
                best_hz = val;
				best_diff = diff;
				best_ctrl = i;
				best_data = j;
			}
			if (val < hz) {
				break;
            }
		}
	}
    mfp.ctrl = best_ctrl;
    mfp.data = best_data;
    return best_hz;
}

void timerA_Stop(void) {
    uint32_t base, vecp;
    uint16_t sr = setsr(0x2700);

    *((volatile uint8_t*)(mfp.base + 0x07)) &= ~(1 << 5);           /* disable */
    *((volatile uint8_t*)(mfp.base + 0x19)) = 0;                    /* stop */

    if (mfp.func_old != 0) {
        base = *((volatile uint8_t*)(mfp.base + 0x17)) & 0xf0;
        vecp = ((base + 13) * 4);
        *((volatile uint32_t*)vecp) = mfp.func_old;
        *((volatile uint8_t*)(mfp.base + 0x07)) &= ~(1 << 5);
        *((volatile uint8_t*)(mfp.base + 0x07)) |= (mfp.enab_old & (1 << 5));
        *((volatile uint8_t*)(mfp.base + 0x13)) &= ~(1 << 5);
        *((volatile uint8_t*)(mfp.base + 0x13)) |= (mfp.mask_old & (1 << 5));
        *((volatile uint8_t*)(mfp.base + 0x0B)) &= ~(1 << 5);       /* pending */
        *((volatile uint8_t*)(mfp.base + 0x0F)) &= ~(1 << 5);       /* service */
        *((volatile uint8_t*)(mfp.base + 0x19)) = mfp.ctrl_old;
        *((volatile uint8_t*)(mfp.base + 0x1f)) = mfp.data_old;
        mfp.func_old = 0;
    }
    setsr(sr);
}

void timerA_Start(void) {
    uint32_t base, vecp;
    uint16_t sr = setsr(0x2700);

    base = *((volatile uint8_t*)(mfp.base + 0x17)) & 0xf0;
    vecp = ((base + 13) * 4);

    if (mfp.func_old == 0) {
        mfp.func_old = *((volatile uint32_t*)vecp);
        mfp.enab_old = *((volatile uint8_t*)(mfp.base + 0x07));
        mfp.mask_old = *((volatile uint8_t*)(mfp.base + 0x13));
        mfp.ctrl_old = *((volatile uint8_t*)(mfp.base + 0x19));
        mfp.data_old = *((volatile uint8_t*)(mfp.base + 0x1f));
    }

    *((volatile uint32_t*)vecp) = mfp.func;
    *((volatile uint8_t*)(mfp.base + 0x19)) = 0;                /* stop */
    *((volatile uint8_t*)(mfp.base + 0x07)) |=  (1 << 5);       /* enable */
    *((volatile uint8_t*)(mfp.base + 0x0B)) &= ~(1 << 5);       /* pending */
    *((volatile uint8_t*)(mfp.base + 0x0F)) &= ~(1 << 5);       /* service */
    *((volatile uint8_t*)(mfp.base + 0x13)) |=  (1 << 5);       /* mask */
    *((volatile uint8_t*)(mfp.base + 0x1f)) = mfp.data;
    *((volatile uint8_t*)(mfp.base + 0x19)) = mfp.ctrl;
    setsr(sr);
}

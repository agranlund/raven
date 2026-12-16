/*-------------------------------------------------------------------------------
 * Raven support software
 * (c) 2024-2026 Anders Granlund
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
#include <tos.h>
#include <linea.h>
#include <stdlib.h>
#include <stdio.h>
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <mint/cookie.h>
#include <mint/osbind.h>
#include <mint/sysvars.h>
#include "raven.h"
#include "rvbios.h"
#include "vga.h"
#include "setup/setup.h"
#include "setup/form_vt.h"


/*----------------------------------------
	Constants
----------------------------------------*/
#define C__MCH_RAVEN        0x00070000UL

#define COL_FG_TOS		    COL_BLACK
#define COL_BG_TOS		    COL_WHITE

#define BOOTSCREEN_HELP     1
#define BOOTSCREEN_NAME     1

#define FONTSIZE_8x8        1
#define FONTSIZE_8x16       2

#define SETUP_ONLY          0

/*----------------------------------------
	Globals
----------------------------------------*/

/*----------------------------------------
	Create or change cookie
----------------------------------------*/
void Setcookie(uint32_t c, uint32_t d)
{
	int32_t cookies_size = 0;
	int32_t cookies_used = 0;
	int32_t cookies_avail = 0;
	uint32_t* jar = (uint32_t*) *((uint32_t*)0x5A0);
	uint32_t* ptr = jar;
	
	/* replace value or find number of free slots */
	while (1){
		cookies_used++;
		if (ptr[0] == c){
			ptr[1] = d;
			return;
		}
		else if (ptr[0] == 0){
			cookies_size = ptr[1];
			break;
		}
		ptr+=2;
	}

	/* grow jar when necessary */
	cookies_avail = cookies_size - cookies_used;
	if (cookies_avail <= 0) {
		int32_t oldsize = (2*4*(cookies_size + 0));
		int32_t newsize = (2*4*(cookies_size + 8));
		uint32_t* newjar = (uint32_t*)Malloc(newsize);
		memcpy(newjar, jar, oldsize);
		*((uint32_t*)0x5A0) = (uint32_t)newjar;
		jar = newjar;
		cookies_size = cookies_size + 8;
	}
	
	/* install cookie */
	jar[(cookies_used<<1)-2] = c;
	jar[(cookies_used<<1)-1] = d;
	jar[(cookies_used<<1)+0] = 0;
	jar[(cookies_used<<1)+1] = cookies_size;
}


/*----------------------------------------
	Locale
----------------------------------------*/

void InstallCookies(void)
{
#if XBNVM
	uint8_t r[4];
	if (NVMaccess(0, 6, 4, r) == 0)
	{
		uint32_t cookie;
		uint16_t country  = (uint16_t)r[0];
		uint16_t keyboard = (uint16_t)r[1];
		uint16_t idt0     = (uint16_t)r[2];
		uint16_t idt1	  = (uint16_t)r[3];

		if (Getcookie(C__AKP,(long*)&cookie) != C_FOUND) {
			Setcookie(C__AKP, (country << 8) | keyboard);
		}

		if (Getcookie(C__IDT,(long*)&cookie) != C_FOUND) {
			Setcookie(C__IDT, (idt0 << 8) | idt1);
		}	
	}
#endif
	
	Setcookie(C_RAVN, (uint32_t)raven());
#if defined(C__MCH_RAVEN)
	Setcookie(C__MCH, C__MCH_RAVEN);
#endif    
}

/*----------------------------------------
	Boot info
----------------------------------------*/
#include "logo.c"

void bootscreen_off(void)
{
	uint32_t i;
	uint32_t* vram = (uint32_t*)Physbase();
    vga_WriteReg(0x3c4, 0x02, 0x0e);
    for (i = 0; i < ((64UL * 1024) / 4); i++) {
        *vram++ = 0;
    }
	vga_WriteReg(0x3c4, 0x02, 0x02);
}

void bootscreen(void)
{
	int p,i,j,k;
    uint16_t* logoHdr = (uint16_t*)logo_bin;
    uint32_t vram_w = (uint32_t)Vdiesc->bytes_lin;
	uint8_t* logo = (uint8_t*)(&logo_bin[64]);
	uint32_t bgcol = (logo[1] & (1<<7)) ? 0xffffffffUL : 0UL;

	/* clear screen */
	/* todo: get background color from logo header data */
	{
		uint32_t* vram = (uint32_t*)Physbase();
		p = (int) (((uint32_t)vram_w * Vdiesc->v_rez_vt) >> 2);
		vga_WriteReg(0x3c4, 0x02, 0x02);
		for (i = 0; i < p; i++) {
			*vram++ = bgcol;
		}
	}

	/* draw logo */
	{
		uint32_t logo_w = (uint32_t)logoHdr[3];
		uint32_t logo_h = (uint32_t)logoHdr[4];
		int16_t logo_p  = logoHdr[5];

		const uint32_t logo_x = (logo_w < (640 >> 3)) ? ((320 - (logo_w << 2)) >> 3) : 0;
		const uint32_t logo_y = (logo_h < 480) ? (240 - (logo_h >> 1)) : 0;

		for (p=0; p<logo_p; p++) {
			uint8_t* vram = (uint8_t*)Physbase();
			vram += (logo_x + (logo_y * vram_w));
			vga_WriteReg(0x3c4, 0x02, (1 << (p+1)));
			for (i=0; i<logo_h-1; i++) {
				for (j=0; j<logo_w; ) {
					uint8_t ctrl = *logo++;
					uint8_t runl = ctrl & 0x7f;
					j += runl;
					if (ctrl & 0x80) {
						uint8_t data = *logo++;
						for (k=0; k<runl; k++) {
							*vram++ = data;
						}
					} else {
						for (k=0; k<runl; k++) {
							*vram++ = *logo++;
						}
					}
				}
				vram += (vram_w - logo_w);
			}
			logo = (uint8_t*)(&logo_bin[64]) + logoHdr[8+p];
		}
		vga_WriteReg(0x3c4, 0x02, 0x02);
	}

    vt_setColor(bgcol ? VT_INVERSE : VT_NORMAL);
    vt_setCursorPos(0, 7);
}

extern LINEA *Linea;
extern VDIESC *Vdiesc;
extern FONTS *Fonts;

typedef struct {
    short v_cel_ht;
    short v_cel_wr;
    short v_cel_mx;
    short v_cel_my;
    short v_fnt_wd;
    short v_fnt_st;
    short v_fnt_nd;
    void* v_fnt_ad;
    short* v_off_ad;
} fnt_data_t;

static fnt_data_t fnt_data_old;

void font_get(fnt_data_t* fnt_data) {
    fnt_data->v_cel_ht = Vdiesc->v_cel_ht;
    fnt_data->v_cel_wr = Vdiesc->v_cel_wr;
    fnt_data->v_cel_mx = Vdiesc->v_cel_mx;
    fnt_data->v_cel_my = Vdiesc->v_cel_my;
    fnt_data->v_fnt_wd = Vdiesc->v_fnt_wd;
    fnt_data->v_fnt_st = Vdiesc->v_fnt_st;
    fnt_data->v_fnt_nd = Vdiesc->v_fnt_nd;
    fnt_data->v_fnt_ad = Vdiesc->v_fnt_ad;
    fnt_data->v_off_ad = Vdiesc->v_off_ad;
}

void font_set(fnt_data_t* fnt_data) {
    Vdiesc->v_cel_ht = fnt_data->v_cel_ht;
    Vdiesc->v_cel_wr = fnt_data->v_cel_wr;
    Vdiesc->v_cel_mx = fnt_data->v_cel_mx;
    Vdiesc->v_cel_my = fnt_data->v_cel_my;
    Vdiesc->v_fnt_wd = fnt_data->v_fnt_wd;
    Vdiesc->v_fnt_st = fnt_data->v_fnt_st;
    Vdiesc->v_fnt_nd = fnt_data->v_fnt_nd;
    Vdiesc->v_fnt_ad = fnt_data->v_fnt_ad;
    Vdiesc->v_off_ad = fnt_data->v_off_ad;
}

void font_setsize(uint16_t idx) {
    FONT_HDR* font = Fonts->font[idx];
    Vdiesc->v_cel_ht = font->frm_hgt;
    Vdiesc->v_cel_wr = Linea->v_lin_wr * font->frm_hgt;
    Vdiesc->v_cel_mx = (Vdiesc->v_rez_hz / font->wcel_wdt) - 1;
    Vdiesc->v_cel_my = (Vdiesc->v_rez_vt / font->frm_hgt) - 1;
    Vdiesc->v_fnt_wd = font->frm_wdt;
    Vdiesc->v_fnt_st = font->ade_lo;
    Vdiesc->v_fnt_nd = font->ade_hi;
    Vdiesc->v_fnt_ad = font->fnt_dta;
    Vdiesc->v_off_ad = font->ch_ofst;
}

/*----------------------------------------
	Boot delay and setup
----------------------------------------*/
int setup(void)
{
	unsigned long boot_delay = 5;

	if (boot_delay > 0) {
		unsigned long dot_tick, cur_tick, start_tick;
		int start_setup = 0;


        #if BOOTSCREEN_NAME
        vt_setCursorPos(79-8, 58);
        printf("RAVEN060");
        #endif        

        #if BOOTSCREEN_HELP
        vt_setCursorPos(1, 58);
		printf("[DEL] Setup");
        #endif

        Cconws(" ");

        start_tick = dot_tick = cur_tick = ticks_get();

		while (cur_tick-start_tick < (200*boot_delay)) {
			if (Cconis() != 0) {
				unsigned long key_pressed = Cnecin();
				unsigned char scancode = (key_pressed >> 16) & 0xff;
				if (scancode == SCANCODE_DELETE) {
					start_setup = 1;
					break;
				}
				else if (scancode == SCANCODE_ESCAPE || scancode == SCANCODE_SPACE /*|| scancode == SCANCODE_LEFTSHIFT*/) {
					break;
				}
			}

			if (cur_tick-dot_tick>200) {
				dot_tick = cur_tick;
/*				Cconws(".");
*/
			}
			cur_tick = ticks_get();
		}
	
		bootscreen_off();

    	Cconws(DEL_BOL "\r");
   		if (start_setup) {
            Cconws(CLEAR_HOME "\r\n");
            font_setsize(FONTSIZE_8x16);
   			setup_main();
   			return 1;
   		}
	}

	return 0;
}


/*----------------------------------------
	Main
----------------------------------------*/

#if 0
static void softload_prg(void) {
	const char* fname = "c:\\raven\\tos.prg";
	if (Fattrib(fname, 0, 0) >= 0) {
		Pexec(0, fname, "", NULL);
	}
}

static void softload_rom(void) {
	uint32_t* dst;
	uint32_t log_addr;
	uint32_t phys_addr;
	uint32_t rom_size;
	uint32_t ram_size;
	int32_t fh = Fopen("c:\\raven\\tos.img", 0);
	if (fh < 0) {
		return;
	}

	/* size it up */
	ram_size = 1024UL * 512;
	rom_size = Fseek(0, fh, 2);
	Fseek(0, fh, 0);
	if (rom_size > ram_size) {
		Fclose(fh);
		return;
	}

	/* work out phys address */
	log_addr = *((uint32_t*)0x5a4);	/* tt ramtop */
	log_addr = (log_addr - ram_size) & 0xFFF00000UL; /* round to mb */
	dst = raven()->mmu_GetPageDescriptor(log_addr);
	phys_addr = 0xFFFFF000UL & *dst;

	/* load image */
	memset((void*)log_addr, 0xff, ram_size);
	Fread(fh, rom_size, (void*)log_addr);

	/* event horizon... */
	ipl_set(0x0700);

	/* init lowram */
	*((uint32_t*)0) = *((uint32_t*)(log_addr+0));
	*((uint32_t*)4) = *((uint32_t*)(log_addr+4));
	for (dst=(uint32_t*)8; (uint32_t)dst<0x1000UL; dst++) {
		*dst = 0;
	}

	/* map and go */
	raven()->mmu_Map(0x00E00000UL, phys_addr, ram_size, 15UL);
	raven()->mmu_Map(0xFFE00000UL, phys_addr, ram_size, 15UL);
	raven()->mmu_Map(0x00E80000UL, phys_addr, ram_size, 15UL);
	raven()->mmu_Map(0xFFE80000UL, phys_addr, ram_size, 15UL);
	raven()->mmu_Invalid(log_addr, 1024UL * 1024);
	raven()->mmu_Flush();
	raven()->cache_Flush();
	raven()->cache_Off();
	((void(*)(void))0xE00000UL)();
}
#endif

static bool is_tsr_only(void) {

	/* check logaddr */
    uint32_t tos = *((uint32_t*)0x4f2); /* _sysbase */
	tos = *((uint32_t*)(tos + 8));		/* os_beg */

	if ((tos >= 0xE00000UL) && (tos < 0xF00000UL)) {
		/* check physaddr against TOS entries in ROM */
		rvtoc_t* toc = raven()->tocptr;
		uint32_t* desc = raven()->mmu_GetPageDescriptor(tos);

		if (toc && desc) {
			for (tos = 0xFFFFF000UL & *desc; toc->id != 0; toc++) {
				/* match against '*TOS' */
				if ((toc->id & 0x00FFFFFFUL) == 0x00544F53UL) {
					if ((tos >= toc->start) && (tos < (toc->start + toc->size))) {
						return false;
					}
				}
			}
		}
	}

	return true;
}

long supermain()
{
    bool tsr_only = false;

    /* fetch pointer rom bios */
	if (raven()->magic != C_RAVN) {
		return -1;
	}

#if !SETUP_ONLY
    /* no boot logo or setup for soft-loaded os's */
    tsr_only = is_tsr_only();
#endif

	/* boot screen */
    if (!tsr_only) {
        linea_init();
        font_get(&fnt_data_old);
        font_setsize(FONTSIZE_8x8);
		Cconws(C_OFF);
        bootscreen();
    }

#if !SETUP_ONLY    
	/* install xbios extensions */
	InstallXbios();
	InstallCookies();

	if (!IdeDriverPresent() && IdeInit()) {
		/* if this is main-rom we'll need ide support right away */
		/* if twisted we need our own driver active in tos also */
		if (!tsr_only || IdeTwisted()) {
			InstallIde();
		}
	}

	/* set current drive to c: */
	if (IdeDriverPresent()) {
		if (!tsr_only) {
			uint16_t bootdev = 2;
			if (*_drvbits & (1 << bootdev)) {
				*_bootdev = bootdev;
				Dsetdrv(bootdev);
			}
		}		
	}

#endif    

	/* setup screen */
    if (!tsr_only) {
		setup();
		vt_setPenColors(COL_FG_TOS, COL_BG_TOS);
        Cconws(CLEAR_HOME "\r\n");
		font_set(&fnt_data_old);
		vt_setCursorPos(0, 0);
    } else {
		bootscreen_off();
	}

#if 0	
	/* optional boot program */
	if (!tsr_only) {
		softload_prg();
		softload_rom();
	}
#endif

	/* prefer driver in bootsector when possible */
	if (IdeInstalled() && !IdeTwisted() && IdeBootsectorDriverPresent()) {
		UninstallIde();
	}

	return 1;
}

long main() {
	if (Supexec(supermain)) {
		Ptermres(_PgmSize, 0);
	}
	return 0;
}

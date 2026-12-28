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
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <mint/cookie.h>
#include <mint/sysvars.h>
#include "rvbios.h"

typedef struct {
	void* rwfunc;
	long cookie_scsi;
	long cookie_xhdi;
	uint32_t drvbits;
	HDINFO pun;
	bool pun_valid;
} osdriver_state_t;

static bool hdd_osdriver;

static BASEPAGE* load_driver_sys(const char* fname) {
    PRGHDR hdr;
    int32_t fresult;
    uint32_t fsize;
	uint8_t* tbase;
    int16_t fp = -1;
	BASEPAGE* bp = NULL;

    /* open file */
    fresult = Fopen(fname, 0);
    if (fresult < 0) {
        goto fail;
    }

    /* retrieve filesize */
    fp = (int16_t)fresult;
    fsize = Fseek(0, fp, 2);
    if (fsize <= sizeof(PRGHDR)) {
        goto fail;
    }

    /* load header */
    Fseek(0, fp, 0);
    if (Fread(fp, sizeof(PRGHDR), (void*)&hdr) < 0) {
        goto fail;
    }

    /* verify signature */
    if (hdr.p_magic != 0x601a) {
        goto fail;
    }

	/* create basepage */
	bp = (BASEPAGE*)Pexec(7, (const char*)hdr.p_reserved2, "", NULL);
	if ((int32_t)bp <= 0) {
		bp = NULL;
		goto fail;
	}

	if ((uint32_t)(bp->p_hitpa - (char*)bp) < fsize) {
		goto fail;
	}

	tbase = (uint8_t*)bp + 256;
	bp->p_tbase = (char*)tbase;
	bp->p_tlen  = hdr.p_tlen;
	bp->p_dbase = bp->p_tbase + hdr.p_tlen;
	bp->p_dlen  = hdr.p_dlen;
	bp->p_bbase = bp->p_dbase + hdr.p_dlen;
	bp->p_blen  = hdr.p_blen;
	bp->p_dta   = bp->p_cmdlin;

	/* load program */
	Fseek(sizeof(PRGHDR), fp, 0);
	Fread(fp, fsize - sizeof(PRGHDR), tbase);

	/* relocate */
    if (hdr.p_reserved3 == 0) {

		uint8_t* relo = tbase;
		uint8_t* relp = tbase + hdr.p_tlen + hdr.p_dlen + hdr.p_slen;
        uint32_t reld = *((uint32_t*)relp);
		relp += 4;

		while (reld) {
			if (reld == 1) {
				relo += 0xfe;
			} else {
				relo += reld;
				*((uint32_t*)relo) += (uint32_t)tbase;
			}
			reld = *relp++;
		}
    }

	/* clear bss */
	memset(tbase + hdr.p_tlen + hdr.p_dlen, 0, hdr.p_blen);
    goto done;

fail:
	if (bp) {
		Mfree(bp);
	}

done:
    if (fp >= 0) {
        Fclose(fp);
    }
    return bp;
}

static BASEPAGE* load_driver(const char* fname) {
	int16_t err;
	char path[24];
	_DTA dta;
	BASEPAGE* bp = NULL;
	_DTA* dta_old = Fgetdta();
	Fsetdta(&dta);

	strcpy(path, "C:\\");
	strncat(path, fname, 13);
	err = Fsfirst(path, 0);
	while ((err == 0) && !bp) {
		strcpy(path, "C:\\");
		strncat(path, dta.dta_name, 13);
		bp = load_driver_sys(path);
		err = Fsnext();
	}
	Fsetdta(dta_old);
	return bp;
}

static void osdriver_invalidate_bufl(void) {
	_BCB* b;
	uint16_t i;
	for (i = 0; i < 2; i++) {
		for (b = ((_BCB**)_bufl)[i]; b; b = b->b_link) {
			if (b->b_bufdrv >= 2)
				b->b_bufdrv = -1;
		}
	}
}

static void osdriver_remove(osdriver_state_t* state) {
	if (hdd_osdriver) {
		HDINFO* pun = *pun_ptr;
		memset(state, 0, sizeof(osdriver_state_t));

		if (Getcookie(C_SCSI, &(state->cookie_scsi)) == C_FOUND) {
			Removecookie(C_SCSI);
		}
		if (Getcookie(C_XHDI, &(state->cookie_xhdi)) == C_FOUND) {
			Removecookie(C_XHDI);
		}

		state->pun_valid = pun ? true : false;
		if (state->pun_valid) {
			memcpy(&state->pun, pun, sizeof(HDINFO));
			pun->puns = 0;
			memset(pun->v_p_un, 0xff, sizeof(pun->v_p_un));
			memset(pun->pstart, 0, sizeof(pun->pstart));
		}

		state->rwfunc = *hdv_rw;
		state->drvbits = *_drvbits;
		*_drvbits &= 3;
		osdriver_invalidate_bufl();
	}
}

static void osdriver_restore(osdriver_state_t* state) {
	if (hdd_osdriver) {
		*hdv_rw = state->rwfunc;

		if (state->cookie_scsi != 0L) {
			Setcookie(C_SCSI, state->cookie_scsi);
		}
		if (state->cookie_xhdi != 0L) {
			Setcookie(C_XHDI, state->cookie_xhdi);
		}
		if (state->pun_valid && *pun_ptr) {
			memcpy(*pun_ptr, &state->pun, sizeof(HDINFO));
		}
		*hdv_rw = state->rwfunc;
		*_drvbits = state->drvbits;
		osdriver_invalidate_bufl();
	}
}

static void hdd_bootdev(void) {
	uint16_t bootdev = 2;
	if (IdeDriverPresent() && (*_drvbits & (1 << bootdev))) {
		*_bootdev = bootdev;
		Dsetdrv(bootdev);
	}
}

void hdd_init(bool tsr_only) {
	/* check if os already had a driver */
	hdd_osdriver = IdeDriverPresent();
	if (hdd_osdriver) {
		return;
	}

	/* need file support inside rvbios for full mode */
	if (!tsr_only && IdeInit()) {
		InstallIde();
		hdd_bootdev();
	}
}


static bool choose_osdriver(void) {
	return hdd_osdriver;
}

static bool choose_rvdriver(void) {
	if (IdeInit()) {
		if (!IdeInstalled()) {
			osdriver_state_t s;
			osdriver_remove(&s);
			if (InstallIde()) {
				return true;
			}
			osdriver_restore(&s);
		}
	}
	return false;
}

static bool choose_bsecdriver(void) {
	/* todo: should really check for emutos specifically */
	/* but in practice this means the same thing */
	if (!hdd_osdriver && IdeInit()) {
		if (!IdeTwisted() && IdeBootsectorDriverPresent()) {
			if (IdeInstalled()) {
				UninstallIde();
			}
			return true;
		}
	}
	return false;
}

static bool choose_sysdriver(void) {
	if (IdeInit() && !IdeTwisted()) {
		if (hdd_osdriver || InstallIde()) {
			BASEPAGE* bp;
			void* oldrw = *hdv_rw;
			bp = load_driver("HDDRIVER.SYS");
			if (bp) {
				osdriver_state_t s;
				osdriver_remove(&s);
				if (IdeInstalled()) {
					UninstallIde();
				}

				cache_flush();
				Pexec(6, NULL, (const char*)bp, NULL);

				if (*hdv_rw != oldrw) {
					IdeSetDosLimits();
					hdd_bootdev();
					return true;
				}
				else if (hdd_osdriver) {
					osdriver_restore(&s);
				}
			}
		}
	}
	return false;
}

typedef bool (*drvfunc_t)(void);
static const drvfunc_t drvfuncs[] = {
	choose_osdriver,
	choose_bsecdriver,
/*	choose_sysdriver,*/
	choose_rvdriver,
};

void hdd_exit(void) {
	unsigned long i;
	bool valid = false;
	for (i=0; (i<sizeof(drvfuncs)/sizeof(drvfuncs[0])) && !valid; i++) {
		drvfunc_t fun = drvfuncs[i];
		if (fun) {
			valid = fun();
		} else {
			break;
		}
	}

	if (valid) {
		hdd_bootdev();
	}
}

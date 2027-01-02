/*-------------------------------------------------------------------------------
 * terminal
 * (c)2026 Anders Granlund
 * Wrapper for launching default shell on TOS, MiNT, MagiC
 *-------------------------------------------------------------------------------
 *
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
 *
 *-----------------------------------------------------------------------------*/
#include <stdlib.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <mint/cookie.h>
#include <mint/basepage.h>
#include <aes.h>

const char* def_tos   = "C:\\TOOLS\\SYS\\EMUCON2\\EMUCON2.TOS";
const char* def_magic = "C:\\GEMSYS\\GEMDESK\\MCMD.TOS";

int main(void) {
    long cookie;
	bool is_magic;
	bool is_mint;
    int16_t isov = 0;
	int16_t isgr = 0;
	const char* prg = 0;
	const char* args = 0;
	char* tosrun = 0;
	char tail[128 + 8 + 2];

    if (appl_init() < 0) {
        return -1;
    }

	is_magic = (Getcookie(C_MagX, &cookie) == C_FOUND) ? true : false;
	is_mint  = (Getcookie(C_MiNT, &cookie) == C_FOUND) ? true : false;

	if (is_mint) {
		shel_envrn(&tosrun, "TOSRUN=");
		if (tosrun && *tosrun) {
			prg = tosrun;
			args = "\002-l";
			isgr = 1;
		}
	}
	else {
    	prg = getenv("SHELL");
		if (!prg || !*prg) {
			if (is_magic) {
				prg = def_magic;
			}
			else {
				prg = def_tos;
			}
		}
	}

	if (prg && *prg) {
		isov = (is_magic || is_mint) ? SHW_PARALLEL : SHW_IMMED;
		shel_write(SHW_EXEC, isgr, isov, prg, args);
	}

    appl_exit();
    return 0;
}

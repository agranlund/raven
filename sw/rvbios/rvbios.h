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
#ifndef _RVBIOS_H_
#define _RVBIOS_H_

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include "raven.h"

#define RVBIOS_VERSION	0x00260406UL

/* main.c */
extern void		Setcookie(uint32_t id, uint32_t value);
extern void		Removecookie(uint32_t id);

/* xbios.c */
extern uint32_t xbc_gettime(void);
extern int16_t	xbc_nvmaccess(uint16_t op, int16_t start, int16_t count, uint8_t* buffer);
extern void     InstallXbios(void);

/* ide.c */
extern bool		IdeInit(void);
extern bool		IdeDriverPresent(void);
extern bool		IdeBootsectorDriverPresent(void);
extern bool		IdeTwisted(void);
extern bool		IdeInstalled(void);
extern bool		InstallIde(void);
extern void		UninstallIde(void);
extern void		IdeSetDosLimits(void);

/* hdd.c */
extern void		hdd_init(bool tsr_only);
extern void		hdd_exit(void);

/* utils.s */
extern uint16_t	ipl_set(uint16_t ipl);
extern uint32_t	pcr_get(void);
extern uint32_t	vbr_get(void);
extern uint32_t cacr_get(void);
extern void     cacr_set(uint32_t value);
extern uint32_t ticks_get(void);
extern void		cache_flush(void);
extern void     cache_set(int16_t enable);

#endif /* _RVBIOS_H_ */


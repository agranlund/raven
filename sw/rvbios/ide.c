/*-------------------------------------------------------------------------------
 * Raven fallback IDE driver
 * (c) 2026 Anders Granlund
 *
 * Heavily derived from EmuTOS ide.c, disk.c, blkdev.c
 * Copyright (C) 2001-2025 The EmuTOS development team
 * https://github.com/emutos/emutos
 * 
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

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#include <stdio.h>

#include <mint/osbind.h>
#include <mint/sysvars.h>
#include <mint/cookie.h>
#include "rvbios.h"

#define ENABLE_IDE	1
#define ENABLE_XHDI 1

extern int16_t	ide_probe(volatile void* addr);					/* idedrv.s */
extern void		ide_delay400(volatile void* altstatus);			/* idedrv.s */
extern void		ide_rdsec(volatile void* data, void* buf);		/* idedrv.s */
extern void		ide_rdsec_swap(volatile void* data, void* buf);	/* idedrv.s */
extern void		ide_wrsec(volatile void* data, void* buf);		/* idedrv.s */
extern void		ide_wrsec_swap(volatile void* data, void* buf);	/* idedrv.s */

#define E_OK			0L
#define EWRITF			(-10L)
#define EREADF			(-11L)
#define EUNDEV			(-15L)
#define EINVFN			(-32L)
#define EACCDN			(-36L)
#define EDRIVE			(-46L)

/*-------------------------------------------------------------------------------
 *
 *	ide
 *
 *-----------------------------------------------------------------------------*/

#define IDE_BASE		0xFFF00000UL
#define IDE_STRIDE		0x40UL
#define IDE_NUM_IF		4
#define IDE_NUM_UNITS	(IDE_NUM_IF * 2)
#define IDE_SECSIZE		512
#define IDE_MAXSECS		128

#define IDE_DATA		0x00
#define IDE_ERROR		0x05
#define IDE_SECCNT		0x09
#define IDE_SECNUM		0x0d
#define IDE_CYLLO		0x11
#define IDE_CYLHI		0x15
#define IDE_HEAD		0x19
#define IDE_STATUS		0x1d
#define IDE_COMMAND		0x1d
#define IDE_ALTSTATUS	0x39
#define IDE_CONTROL		0x39

#define IDE_REG(b,r)	(*((volatile uint8_t*)((b) + (r))))

#define IDE_CMD_IDENTIFY	0xec
#define IDE_CMD_READ		0x20
#define IDE_CMD_WRITE		0x30

#define IDE_MODE_LBA	(1 << 6)
#define IDE_DEVICE(n)	((n) << 4)

#define IDE_CTRL_nIEN	(1 << 1)
#define IDE_CTRL_SRST	(1 << 2)

#define IDE_ST_ERR		(1 << 0)
#define IDE_ST_DRQ		(1 << 3)
#define IDE_ST_DF		(1 << 5)
#define IDE_ST_DRDY		(1 << 6)
#define IDE_ST_BSY		(1 << 7)

#define IDE_ID_MODEL	27
#define IDE_ID_CAPS		49
#define IDE_ID_LBA		0x0200
#define IDE_ID_LBA28	60

#define IDE_DEV_NONE	0
#define IDE_DEV_UNKNOWN	1
#define IDE_DEV_ATA		2

/* 200Hz ticks */
#define TIMEOUT_SHORT	20
#define TIMEOUT_XFER	600
#define TIMEOUT_LONG	600

typedef struct {
	uint32_t	base;
	uint8_t		present;
	uint8_t		twisted;
	uint8_t		dev[2];
} ide_if_t;

static ide_if_t ide_if[IDE_NUM_IF];
static uint16_t ide_ident[IDE_SECSIZE / 2];
static uint32_t ide_size[IDE_NUM_UNITS];
static uint32_t ide_access[IDE_NUM_UNITS];
static char ide_model[IDE_NUM_UNITS][41];
uint8_t ide_unitmap;


#define ide_delay(b)	ide_delay400((volatile void*)((b) + IDE_ALTSTATUS))

static void ide_sleep(uint32_t t) {
	uint32_t end = ticks_get() + t + 1;
	while (ticks_get() < end);
}

static bool ide_wait(uint32_t b, uint8_t mask, uint8_t val, uint32_t t) {
	uint32_t end = ticks_get() + t;
	ide_delay(b);
	do {
		if ((IDE_REG(b, IDE_ALTSTATUS) & mask) == val)
			return true;
	} while (ticks_get() < end);
	return false;
}

#define ide_wait_ready(b,t)		ide_wait(b, IDE_ST_BSY | IDE_ST_DRQ, 0, t)
#define ide_wait_notbusy(b,t)	ide_wait(b, IDE_ST_BSY, 0, t)

static bool ide_select(uint32_t b, uint16_t dev) {
	if (!ide_wait_ready(b, TIMEOUT_SHORT))
		return false;
	IDE_REG(b, IDE_HEAD) = IDE_DEVICE(dev);
	return ide_wait_ready(b, TIMEOUT_SHORT);
}

static uint16_t ide_get_start_count(uint32_t b) {
	ide_wait_ready(b, TIMEOUT_SHORT);
	return ((uint16_t)IDE_REG(b, IDE_SECNUM) << 8) | IDE_REG(b, IDE_SECCNT);
}

static void ide_set_start_count(uint32_t b, uint8_t secnum, uint8_t seccnt) {
	ide_wait_ready(b, TIMEOUT_SHORT);
	IDE_REG(b, IDE_SECNUM) = secnum;
	IDE_REG(b, IDE_SECCNT) = seccnt;
}

static void ide_rw_start(uint32_t b, uint16_t dev, uint32_t sector, uint16_t count, uint8_t cmd) {
	ide_set_start_count(b, (uint8_t)sector, (uint8_t)count);
	ide_wait_ready(b, TIMEOUT_SHORT);
	IDE_REG(b, IDE_CYLHI) = (uint8_t)(sector >> 16);
	IDE_REG(b, IDE_CYLLO) = (uint8_t)(sector >> 8);
	ide_wait_ready(b, TIMEOUT_SHORT);
	IDE_REG(b, IDE_HEAD) = IDE_MODE_LBA | IDE_DEVICE(dev) | (uint8_t)((sector >> 24) & 0x0f);
	IDE_REG(b, IDE_COMMAND) = cmd;
}

static int32_t ide_read(uint8_t cmd, uint16_t ifnum, uint16_t dev, uint32_t sector, uint16_t count, uint8_t* buf, bool swap) {
	ide_if_t* inf = &ide_if[ifnum];
	uint32_t b = inf->base;
	volatile void* data = (volatile void*)(inf->twisted ? (b + 1) : b);
	int32_t rc = E_OK;
	uint8_t status;

	if (!ide_select(b, dev))
		return EREADF;

	ide_rw_start(b, dev, sector, count, cmd);

	while (count > 0) {
		if (!ide_wait_notbusy(b, TIMEOUT_XFER))
			return EREADF;

		status = IDE_REG(b, IDE_ALTSTATUS);
		status = IDE_REG(b, IDE_STATUS);
		if (!(status & IDE_ST_DRQ) || (status & (IDE_ST_DF | IDE_ST_ERR))) {
			rc = EREADF;
			break;
		}

		if (swap) {
			ide_rdsec_swap(data, buf);
		} else {
			ide_rdsec(data, buf);
		}
		buf += IDE_SECSIZE;
		count--;
	}

	if (!ide_wait_notbusy(b, TIMEOUT_SHORT))
		return EREADF;

	status = IDE_REG(b, IDE_ALTSTATUS);
	status = IDE_REG(b, IDE_STATUS);
	if (status & (IDE_ST_BSY | IDE_ST_DF | IDE_ST_DRQ | IDE_ST_ERR))
		rc = EREADF;

	return rc;
}

static int32_t ide_write(uint8_t cmd, uint16_t ifnum, uint16_t dev, uint32_t sector, uint16_t count, uint8_t* buf, bool swap) {
	ide_if_t* inf = &ide_if[ifnum];
	uint32_t b = inf->base;
	volatile void* data = (volatile void*)(inf->twisted ? (b + 1) : b);
	int32_t rc = E_OK;
	uint8_t status;

	if (!ide_select(b, dev))
		return EWRITF;

	ide_rw_start(b, dev, sector, count, cmd);

	if (!ide_wait_notbusy(b, TIMEOUT_SHORT))
		return EWRITF;

	while (count > 0) {
		status = IDE_REG(b, IDE_STATUS);
		if (!(status & IDE_ST_DRQ) || (status & (IDE_ST_DF | IDE_ST_ERR)))
			rc = EWRITF;

		if (rc == E_OK) {
			if (swap) {
				ide_wrsec_swap(data, buf);
			} else {
				ide_wrsec(data, buf);
			}
		}

		if (!ide_wait_notbusy(b, TIMEOUT_XFER))
			return EWRITF;

		if (rc != E_OK)
			break;

		buf += IDE_SECSIZE;
		count--;
	}

	status = IDE_REG(b, IDE_ALTSTATUS);
	status = IDE_REG(b, IDE_STATUS);
	if (status & (IDE_ST_BSY | IDE_ST_DF | IDE_ST_DRQ | IDE_ST_ERR))
		rc = EWRITF;

	return rc;
}

static int32_t ide_rw(int16_t rw, uint32_t sector, uint32_t count, uint8_t* buf, int16_t unit, bool swap) {
	uint16_t ifnum, dev;

	if ((unit < 0) || (unit >= IDE_NUM_UNITS))
		return EUNDEV;

	ifnum = unit >> 1;
	dev = unit & 1;
	if (ide_if[ifnum].dev[dev] != IDE_DEV_ATA)
		return EUNDEV;

	while (count > 0) {
		uint16_t n = (count > IDE_MAXSECS) ? IDE_MAXSECS : (uint16_t)count;
		int32_t rc;

		/* lba28 only */
		if ((sector + n) > 0x10000000UL)
			return rw ? EWRITF : EREADF;

		rc = rw ? ide_write(IDE_CMD_WRITE, ifnum, dev, sector, n, buf, swap)
				: ide_read(IDE_CMD_READ, ifnum, dev, sector, n, buf, swap);
		if (rc < 0)
			return rc;

		buf += ((uint32_t)n * IDE_SECSIZE);
		sector += n;
		count -= n;
	}

	ide_access[unit] = ticks_get();
	return E_OK;
}

/*-------------------------------------------------------------------------------
 *	detection
 *-----------------------------------------------------------------------------*/

 /* used by duplicate interface detection logic */
#define IDE_MAGIC_SECNUM	0xcc
#define IDE_MAGIC_SECCNT	0x33

/*
 * set a special value in the sector number/count registers of
 * device 0 in the specified interface
*/
static void ide_set_magic(uint32_t b, uint16_t ifnum) {
	IDE_REG(b, IDE_HEAD) = IDE_DEVICE(0);
	ide_delay(b);
	IDE_REG(b, IDE_SECNUM) = (uint8_t)(IDE_MAGIC_SECNUM + ifnum);
	IDE_REG(b, IDE_SECCNT) = (uint8_t)(IDE_MAGIC_SECCNT + ifnum);
}

/*
 * check for special value in the sector number/count
 * registers of device 0 in the specified interface
*/
static bool ide_check_magic(uint32_t b, uint16_t ifnum) {
	return (IDE_REG(b, IDE_SECNUM) == (uint8_t)(IDE_MAGIC_SECNUM + ifnum)) &&
		   (IDE_REG(b, IDE_SECCNT) == (uint8_t)(IDE_MAGIC_SECCNT + ifnum));
}

/*
 * check if an interface is a ghost by checking if it has
 * overwritten the magic number of a previous interface
*/
static bool ide_is_ghost(uint16_t ifnum) {
	uint16_t i;
	for (i = 0; i < ifnum; i++) {
		if (ide_if[i].present && ide_check_magic(ide_if[i].base, ifnum))
			return true;
	}
	return false;
}

/*
 * determine if a specific interface really exists, allowing for
 * incomplete hardware address decoding and twisted cables
*/
static bool ide_if_exists(uint16_t ifnum, uint32_t end) {
	uint32_t regular = IDE_BASE + (ifnum * IDE_STRIDE);
	uint32_t twisted = regular - 1;
	bool allow_twisted = ide_probe((volatile void*)(twisted + IDE_CONTROL)) ? true : false;
	bool regular_done = false;
	bool twisted_done = allow_twisted ? false : true;

	IDE_REG(regular, IDE_CONTROL) = IDE_CTRL_nIEN;
	if (allow_twisted)
		IDE_REG(twisted, IDE_CONTROL) = IDE_CTRL_nIEN;

	ide_delay(regular);
	do {
		if (!(IDE_REG(regular, IDE_ALTSTATUS) & IDE_ST_BSY)) {
			ide_set_magic(regular, ifnum);
			if (ide_check_magic(regular, ifnum)) {
				ide_if[ifnum].base = regular;
				ide_if[ifnum].twisted = 0;
				return !ide_is_ghost(ifnum);
			}
			regular_done = true;
		}
		if (allow_twisted && !(IDE_REG(twisted, IDE_ALTSTATUS) & IDE_ST_BSY)) {
			ide_set_magic(twisted, ifnum);
			if (ide_check_magic(twisted, ifnum)) {
				ide_if[ifnum].base = twisted;
				ide_if[ifnum].twisted = 1;
				return !ide_is_ghost(ifnum);
			}
			twisted_done = true;
		}
	} while ((ticks_get() < end) && (!regular_done || !twisted_done));

	return false;
}

static void ide_reset(uint16_t ifnum) {
	ide_if_t* inf = &ide_if[ifnum];
	uint32_t b = inf->base;

	IDE_REG(b, IDE_CONTROL) = IDE_CTRL_SRST | IDE_CTRL_nIEN;
	ide_sleep(1);
	IDE_REG(b, IDE_CONTROL) = IDE_CTRL_nIEN;
	ide_delay(b);

	if ((inf->dev[0] != IDE_DEV_NONE) || (inf->dev[1] != IDE_DEV_NONE))
		ide_wait(b, IDE_ST_BSY | IDE_ST_DRDY, IDE_ST_DRDY, TIMEOUT_LONG);
}

static void ide_detect_devices(uint16_t ifnum) {
	ide_if_t* inf = &ide_if[ifnum];
	uint32_t b = inf->base;
	uint16_t i;

	IDE_REG(b, IDE_CONTROL) = IDE_CTRL_nIEN;

	for (i = 0; i < 2; i++) {
		ide_select(b, i);
		ide_set_start_count(b, 0xaa, 0x55);
		ide_set_start_count(b, 0x55, 0xaa);
		ide_set_start_count(b, 0xaa, 0x55);
		inf->dev[i] = (ide_get_start_count(b) == 0xaa55) ? IDE_DEV_UNKNOWN : IDE_DEV_NONE;
	}

	ide_select(b, 0);
	ide_reset(ifnum);

	for (i = 0; i < 2; i++) {
		uint8_t status;
		uint16_t sig;
		ide_select(b, i);
		if (ide_get_start_count(b) != 0x0101) {
			inf->dev[i] = IDE_DEV_NONE;
			continue;
		}
		status = IDE_REG(b, IDE_STATUS);
		sig = ((uint16_t)IDE_REG(b, IDE_CYLHI) << 8) | IDE_REG(b, IDE_CYLLO);
		/* PATA / SATA signature */
		inf->dev[i] = ((status != 0) && ((sig == 0x0000) || (sig == 0xc33c))) ? IDE_DEV_ATA : IDE_DEV_NONE;
	}
}

static void ide_get_model(uint16_t unit) {
	char* m = ide_model[unit];
	int16_t i;
	for (i = 0; i < 20; i++) {
		m[(i * 2) + 0] = (char)(ide_ident[IDE_ID_MODEL + i] >> 8);
		m[(i * 2) + 1] = (char)ide_ident[IDE_ID_MODEL + i];
	}
	for (i = 40; (i > 0) && (m[i - 1] == ' '); i--);
	m[i] = 0;
}

static bool ide_init(void) {
	uint32_t end = ticks_get() + TIMEOUT_LONG;
	bool found = false;
	uint16_t i;

	for (i = 0; i < IDE_NUM_IF; i++) {
		uint32_t b = IDE_BASE + (i * IDE_STRIDE);
		ide_if[i].base = b;
		ide_if[i].twisted = 0;
		ide_if[i].dev[0] = ide_if[i].dev[1] = IDE_DEV_NONE;
		ide_if[i].present = 0;
		if (ide_probe((volatile void*)(b + IDE_STATUS)) && ide_if_exists(i, end))
			ide_if[i].present = 1;
	}

	for (i = 0; i < IDE_NUM_IF; i++) {
		if (ide_if[i].present) {
			ide_detect_devices(i);
		}
	}

	/* identify is byteswapped on a twisted cable; no support for chs-only drives */
	ide_unitmap = 0;
	for (i = 0; i < IDE_NUM_UNITS; i++) {
		ide_if_t* inf = &ide_if[i >> 1];
		ide_size[i] = 0;
		if (inf->dev[i & 1] == IDE_DEV_ATA) {
			if ((ide_read(IDE_CMD_IDENTIFY, i >> 1, i & 1, 0, 1, (uint8_t*)ide_ident, inf->twisted) != E_OK) ||
				!(ide_ident[IDE_ID_CAPS] & IDE_ID_LBA)) {
				inf->dev[i & 1] = IDE_DEV_NONE;
			} else {
				ide_size[i] = ((uint32_t)ide_ident[IDE_ID_LBA28 + 1] << 16) | ide_ident[IDE_ID_LBA28];
				ide_get_model(i);
				ide_unitmap |= (1 << i);
				found = true;
			}
		}
	}

	return found;
}

/*-------------------------------------------------------------------------------
 *
 *	partitions
 *
 *-----------------------------------------------------------------------------*/

#define NUM_DRIVES		32

/* atari root sector */
#define RS_ICDPART		0x156
#define RS_HDSIZ		0x1c2
#define RS_PART			0x1c6
#define PI_SIZE			12
#define PI_FLG			0
#define PI_ID			1
#define PI_ST			4
#define PI_SIZ			8

/* dos mbr */
#define MBR_ENTRY		0x1be
#define MBR_SIZE		16
#define MBR_TYPE		4
#define MBR_START		8
#define MBR_SIZ			12
#define MBR_BOOTSIG		0x1fe

/* fat boot sector */
#define BS_BPS			0x0b
#define BS_SPC			0x0d
#define BS_RES			0x0e
#define BS_FAT			0x10
#define BS_DIR			0x11
#define BS_SEC			0x13
#define BS_SPF			0x16
#define BS_SEC2			0x20

#define RD_BE16(p)		(*((uint16_t*)(p)))
#define RD_BE32(p)		(*((uint32_t*)(p)))
#define RD_LE16(p)		((((uint16_t)((uint8_t*)(p))[1]) << 8) | ((uint8_t*)(p))[0])
#define RD_LE32(p)		((((uint32_t)RD_LE16(((uint8_t*)(p)) + 2)) << 16) | RD_LE16(p))

typedef struct {
	uint16_t	recsiz;
	uint16_t	clsiz;
	uint16_t	clsizb;
	uint16_t	rdlen;
	uint16_t	fsiz;
	uint16_t	fatrec;
	uint16_t	datrec;
	uint16_t	numcl;
	uint16_t	bflags;
} ide_bpb_t;

typedef struct {
	uint32_t	start;
	uint32_t	size;
	uint8_t		unit;
	uint8_t		id[3];
	uint8_t		forcech;
	ide_bpb_t	bpb;
} ide_part_t;

static ide_part_t ide_part[NUM_DRIVES];
uint32_t ide_drvmap;
static uint32_t ide_drvfree;
static uint8_t ide_swap[IDE_NUM_UNITS];
static uint16_t ide_sect[IDE_SECSIZE / 2];
static uint16_t ide_sect2[IDE_SECSIZE / 2];

/* ide0 master, ide1 master, ide0 slave, ide1 slave, ... */
static const uint8_t ide_scan_order[IDE_NUM_UNITS] = { 0, 2, 1, 3, 4, 6, 5, 7 };

static bool ide_ok_id(const uint8_t* id) {
	static const char ids[] = "GEMBGMLNXSWPMIXUNXQWAMACF32RAW";
	uint16_t i;
	for (i = 0; i < (sizeof(ids) - 1); i += 3) {
		if (memcmp(id, &ids[i], 3) == 0)
			return true;
	}
	return false;
}

/* check valid gemdos partition */
static bool ide_fs_id(const uint8_t* id) {
	if ((memcmp(id, "GEM", 3) == 0) || (memcmp(id, "BGM", 3) == 0))
		return true;
	if ((id[0] == 0) && (id[1] == 'D')) {
		switch (id[2]) {
			case 0x01:
			case 0x04:
			case 0x06:
			case 0x0e:
				return true;
		}
	}
	return false;
}

static bool ide_valid_part(const uint8_t* pi, uint32_t hdsiz) {
	uint32_t st = RD_BE32(pi + PI_ST);
	uint32_t siz = RD_BE32(pi + PI_SIZ);
	return ((pi[PI_FLG] & 1) && (st <= hdsiz) && ((st + siz) <= hdsiz)) ? true : false;
}

static uint32_t ide_nopart_size(const uint8_t* s) {
	uint8_t spc = s[BS_SPC];
	uint8_t fat = s[BS_FAT];

	if ((RD_LE16(s + BS_BPS) == 0) || (RD_LE16(s + BS_RES) == 0))
		return 0;

	if ((spc == 0) || (spc & (spc - 1)))
		return 0;

	if ((fat != 1) && (fat != 2))
		return 0;

	if (RD_LE16(s + BS_SEC) != 0)
		return (uint32_t)RD_LE16(s + BS_SEC);

	return RD_LE32(s + BS_SEC2);
}

static void ide_byteswap(uint16_t* p) {
	uint16_t i;
	for (i = 0; i < (IDE_SECSIZE / 2); i++, p++) {
		*p = (*p << 8) | (*p >> 8);
	}
}

static bool ide_is_byteswapped(const uint8_t* s) {
	uint8_t id[3];
	if (RD_BE16(s + MBR_BOOTSIG) == 0xaa55)
		return true;

	id[0] = s[RS_PART + PI_FLG];
	id[1] = s[RS_PART + PI_ID + 2];
	id[2] = s[RS_PART + PI_ID + 1];
	return ide_ok_id(id);
}

static int16_t ide_add_part(uint16_t unit, const uint8_t* id, uint32_t start, uint32_t size) {
	ide_part_t* p;
	int16_t drv;

	for (drv = 0; (drv < NUM_DRIVES) && !(ide_drvfree & (1UL << drv)); drv++) {
	}
	
	if (drv >= NUM_DRIVES)
		return -1;

	p = &ide_part[drv];
	p->start = start;
	p->size = size;
	p->unit = (uint8_t)unit;
	p->id[0] = id[0];
	p->id[1] = id[1];
	p->id[2] = id[2];
	p->forcech = 0;
	p->bpb.recsiz = 0;
	ide_drvfree &= ~(1UL << drv);
	ide_drvmap |= (1UL << drv);
	return 0;
}

static int16_t ide_scan_mbr(uint16_t unit) {
	uint8_t* s = (uint8_t*)ide_sect;
	uint32_t offs = 0;
	uint32_t first = 0;
	uint32_t next;
	uint16_t i;

	do {
		next = 0;
		for (i = 0; i < 4; i++) {
			uint8_t* e = s + MBR_ENTRY + (i * MBR_SIZE);
			uint32_t start = RD_LE32(e + MBR_START);
			uint32_t size = RD_LE32(e + MBR_SIZ);
			uint8_t id[3];

			if ((e[MBR_TYPE] == 0) || (size == 0))
				continue;

			switch (e[MBR_TYPE]) {
				case 0x05:
				case 0x0f:
					/* extended chain entries are relative to the first ebr */
					if (next == 0)
						next = start + first;
					break;
				case 0x01:
				case 0x04:
				case 0x06:
				case 0x0e:
				case 0x0b:
				case 0x0c:
				case 0x83:
					id[0] = 0;
					id[1] = 'D';
					id[2] = e[MBR_TYPE];
					if (ide_add_part(unit, id, start + offs, size) < 0)
						return -1;
					break;
			}
		}

		if (next != 0) {
			if (first == 0)
				first = next;
			offs = next;
			if (ide_rw(0, next, 1, s, unit, ide_swap[unit]) != E_OK)
				offs = next = 0;
		}
	} while (next != 0);

	return 1;
}

static int16_t ide_scan_unit(uint16_t unit) {
	uint8_t* s = (uint8_t*)ide_sect;
	uint8_t* x = (uint8_t*)ide_sect2;
	uint8_t* pi;
	uint32_t hdsiz;
	bool xgm = false;
	uint16_t i;

	ide_swap[unit] = 0;
	if (ide_rw(0, 0, 1, s, unit, false) != E_OK)
		return -1;

	if (ide_is_byteswapped(s)) {
		ide_byteswap(ide_sect);
		ide_swap[unit] = 1;
	}

	if (RD_BE16(s + MBR_BOOTSIG) == 0x55aa) {
		uint32_t size = ide_nopart_size(s);
		if (size == 0)
			return ide_scan_mbr(unit);
		return (ide_add_part(unit, (const uint8_t*)"BGM", 0, size) < 0) ? -1 : 1;
	}

	/* no magic, assume atari root sector if any primary entry looks sane */
	hdsiz = RD_BE32(s + RS_HDSIZ);
	for (i = 0; i < 4; i++) {
		if (ide_valid_part(s + RS_PART + (i * PI_SIZE), hdsiz))
			break;
	}
	if (i >= 4)
		return 0;

	for (i = 0; i < 4; i++) {
		uint32_t ext, sect;
		pi = s + RS_PART + (i * PI_SIZE);

		if (!(pi[PI_FLG] & 1))
			continue;

		if (memcmp(pi + PI_ID, "XGM", 3) != 0) {
			if (!ide_ok_id(pi + PI_ID))
				continue;
			if (ide_add_part(unit, pi + PI_ID, RD_BE32(pi + PI_ST), RD_BE32(pi + PI_SIZ)) < 0)
				break;
			continue;
		}

		/* xgm chain: part[0] is relative to its own sector, part[1] to the first xgm */
		xgm = true;
		sect = ext = RD_BE32(pi + PI_ST);
		while (1) {
			uint8_t* p0 = x + RS_PART;
			uint8_t* p1 = x + RS_PART + PI_SIZE;

			if (ide_rw(0, sect, 1, x, unit, ide_swap[unit]) != E_OK)
				return 0;
			if (!(p0[PI_FLG] & 1))
				break;
			if (ide_add_part(unit, p0 + PI_ID, sect + RD_BE32(p0 + PI_ST), RD_BE32(p0 + PI_SIZ)) < 0)
				break;
			if (!(p1[PI_FLG] & 1) || (memcmp(p1 + PI_ID, "XGM", 3) != 0))
				break;
			sect = ext + RD_BE32(p1 + PI_ST);
		}
	}

	/* icd/supra: only without xgm, and only if the first entry looks sane */
	if (!xgm) {
		pi = s + RS_ICDPART;
		if (ide_ok_id(pi + PI_ID)) {
			for (i = 0; i < 8; i++, pi += PI_SIZE) {
				if (!(pi[PI_FLG] & 1) || !ide_ok_id(pi + PI_ID))
					continue;
				if (ide_add_part(unit, pi + PI_ID, RD_BE32(pi + PI_ST), RD_BE32(pi + PI_SIZ)) < 0)
					break;
			}
		}
	}

	return 1;
}

static void ide_scan(void) {
	uint16_t i;

	ide_drvmap = 0;
	ide_drvfree = ~(*_drvbits) & ~3UL;

	for (i = 0; i < IDE_NUM_UNITS; i++) {
		uint16_t unit = ide_scan_order[i];
		if (ide_if[unit >> 1].dev[unit & 1] == IDE_DEV_ATA)
			ide_scan_unit(unit);
	}
}

/*-------------------------------------------------------------------------------
 *
 *	driver
 *
 *-----------------------------------------------------------------------------*/

extern void		ide_install_vectors(void);				/* idedrv.s */
extern void		ide_remove_vectors(void);				/* idedrv.s */
extern int32_t	ide_critic(int16_t err, int16_t dev);	/* idedrv.s */
extern void		ide_dummy_ptermres_for_magic(void);		/* idedrv.s */

#define ESECNF			(-8L)
#define E_CHNG			(-14L)
#define CRITIC_RETRY	0x00010000L

#define IDE_RW_WRITE	1
#define IDE_RW_PHYS		8
#define IDE_RW_NOSWAP	128

#define IDE_MAJOR_FIRST	16
#define IDE_PHYS_FIRST	(2+IDE_MAJOR_FIRST)

#define MAX_LOGSEC		32768U
#define MAX_CLUSTER		32768UL
#define MAX_FAT12_CL	4084
#define MAX_FAT16_CL	65524UL

typedef struct {
	int16_t		rw;
	uint8_t*	buf;
	int16_t		cnt;
	int16_t		recnr;
	int16_t		dev;
	int32_t		lrecnr;
} ide_rwargs_t;

typedef struct {
	uint16_t	puns;
	uint8_t		pun[16];
	uint32_t	start[16];
	uint32_t	cookie;
	uint32_t*	cookie_ptr;
	uint16_t	version;
	uint16_t	max_sect_siz;
	uint32_t	reserved[16];
} ide_pun_t;

typedef struct ide_bcb_s {
	struct ide_bcb_s* link;
	int16_t		drv;
	int16_t		typ;
	int16_t		rec;
	int16_t		dirty;
	void*		dmd;
	uint8_t*	buf;
} ide_bcb_t;

static ide_pun_t ide_pun;
static ide_pun_t* ide_oldpun;
static int16_t ide_oldbootdev;
static bool ide_ready;
static bool ide_installed;
static bool ide_newbufl;

static int32_t ide_getbpb(int16_t dev) {
	ide_part_t* p = &ide_part[dev];
	uint8_t* s = (uint8_t*)ide_sect;
	uint16_t recsiz, res, spc;
	uint32_t clsizb, numcl;
	int32_t rc;

	p->bpb.recsiz = 0;
	if (!ide_fs_id(p->id))
		return 0;

	do {
		rc = ide_rw(0, p->start, 1, s, p->unit, ide_swap[p->unit]);
		if (rc < 0)
			rc = ide_critic((int16_t)rc, dev);
	} while (rc == CRITIC_RETRY);
	if (rc < 0)
		return 0;

	recsiz = RD_LE16(s + BS_BPS);
	spc = s[BS_SPC];
	clsizb = (uint32_t)spc * recsiz;
	if ((recsiz < IDE_SECSIZE) || (recsiz & (IDE_SECSIZE - 1)) || (recsiz > ide_pun.max_sect_siz))
		return 0;
	if ((clsizb == 0) || (clsizb > MAX_CLUSTER))
		return 0;
	if (s[BS_FAT] > 2)
		return 0;

	/* atari tos always uses the 2nd fat */
	res = RD_LE16(s + BS_RES);
	p->bpb.clsiz = spc;
	p->bpb.clsizb = (uint16_t)clsizb;
	p->bpb.rdlen = (uint16_t)((((uint32_t)RD_LE16(s + BS_DIR) * 32) + recsiz - 1) / recsiz);
	p->bpb.fsiz = RD_LE16(s + BS_SPF);
	p->bpb.fatrec = (res ? res : 1) + p->bpb.fsiz;
	p->bpb.datrec = p->bpb.fatrec + p->bpb.fsiz + p->bpb.rdlen;

	numcl = RD_LE16(s + BS_SEC);
	if (numcl == 0)
		numcl = RD_LE32(s + BS_SEC2);
	numcl = (numcl < p->bpb.datrec) ? 0 : ((numcl - p->bpb.datrec) / spc);
	if ((numcl > MAX_FAT16_CL) || (p->bpb.fsiz == 0))
		return 0;

	p->bpb.numcl = (uint16_t)numcl;
	p->bpb.bflags = (numcl > MAX_FAT12_CL) ? 1 : 0;
	p->bpb.recsiz = recsiz;
	return (int32_t)&p->bpb;
}

int32_t ide_hdv_bpb(int16_t dev) {
	ide_part[dev].forcech = 0;
	return ide_getbpb(dev);
}

int32_t ide_hdv_mediach(int16_t dev) {
	return ide_part[dev].forcech ? 2 : 0;
}

int32_t ide_hdv_rw(ide_rwargs_t* a) {
	uint32_t sector = (a->recnr != -1) ? (uint32_t)(uint16_t)a->recnr : (uint32_t)a->lrecnr;
	uint32_t count = (uint16_t)a->cnt;
	bool logical = (a->rw & IDE_RW_PHYS) ? false : true;
	int16_t unit;
	bool swap;
	int32_t rc;

	if (logical) {
		ide_part_t* p = &ide_part[a->dev];
		uint32_t n = p->bpb.recsiz / IDE_SECSIZE;

		/* xhdi 1.10: no bpb (fat32, ext2, raw..) uses the physical block size */
		if (n == 0)
			n = 1;

		/* altering logical sector 0 forces a media change */
		if (p->forcech)
			return E_CHNG;
		if ((a->rw & IDE_RW_WRITE) && (sector == 0))
			p->forcech = 1;

		count *= n;
		sector *= n;
		if ((sector + count) > p->size)
			return ESECNF;

		sector += p->start;
		unit = p->unit;
		swap = ide_swap[unit];
	} else {
		unit = a->dev - IDE_PHYS_FIRST;
		if ((sector + count) > ide_size[unit])
			return ESECNF;
		swap = (a->rw & IDE_RW_NOSWAP) ? false : ide_swap[unit];
	}

	do {
		rc = ide_rw(a->rw & IDE_RW_WRITE, sector, count, a->buf, unit, swap);
		if ((rc < 0) && logical)
			rc = ide_critic((int16_t)rc, a->dev);
	} while (rc == CRITIC_RETRY);

	if (!(a->rw & IDE_RW_WRITE))
		cache_flush();

	return rc;
}

static bool ide_bufl(uint16_t size) {
	ide_bcb_t** bufl = (ide_bcb_t**)0x4b2;
	ide_bcb_t* b;
	uint8_t* mem;
	uint16_t i, n;

	for (i = 0, n = 0; i < 2; i++) {
		for (b = bufl[i]; b; b = b->link)
			n++;
	}

	/* magic has empty _bufl and expects us to allocate */
	/* one which it will adopt on a Ptermres */
	if (n == 0) {
		mem = (uint8_t*)Malloc(4UL * (sizeof(ide_bcb_t) + size));
		if ((mem == NULL) || ((int32_t)mem < 0))
			return false;
		for (i = 0; i < 4; i++) {
			b = (ide_bcb_t*)mem;
			mem += sizeof(ide_bcb_t);
			b->link = bufl[i >> 1];
			b->drv = -1;
			b->typ = 0;
			b->rec = 0;
			b->dirty = 0;
			b->dmd = NULL;
			b->buf = mem;
			mem += size;
			bufl[i >> 1] = b;
		}
		ide_newbufl = true;
		return true;
	}

	mem = (uint8_t*)Malloc((uint32_t)n * size);
	if ((mem == NULL) || ((int32_t)mem < 0))
		return false;

	for (i = 0; i < 2; i++) {
		for (b = bufl[i]; b; b = b->link) {
			b->buf = mem;
			b->drv = -1;
			b->dirty = 0;
			mem += size;
		}
	}
	return true;
}

static uint16_t ide_login(void) {
	uint16_t maxsec = IDE_SECSIZE;
	uint16_t i;
	for (i = 0; i < NUM_DRIVES; i++) {
		if ((ide_drvmap & (1UL << i)) && ide_hdv_bpb(i)) {
			if (ide_part[i].bpb.recsiz > maxsec)
				maxsec = ide_part[i].bpb.recsiz;
		}
	}
	return maxsec;
}

static void ide_pun_setup(void) {
	int16_t last = -1;
	uint16_t i;

	ide_pun.puns = 0;
	for (i = 0; i < 16; i++) {
		ide_pun.pun[i] = 0xff;
		ide_pun.start[i] = 0;
		ide_pun.reserved[i] = 0;
		if (ide_drvmap & (1UL << i)) {
			if (ide_part[i].unit != last) {
				ide_pun.puns++;
				last = ide_part[i].unit;
			}
			ide_pun.pun[i] = IDE_MAJOR_FIRST + ide_part[i].unit;
			ide_pun.start[i] = ide_part[i].start;
		}
	}
	ide_pun.cookie = 0x41484449UL;
	ide_pun.cookie_ptr = &ide_pun.cookie;
	ide_pun.version = 0x300;
}

/*-------------------------------------------------------------------------------
 *
 *	xhdi
 *
 *-----------------------------------------------------------------------------*/

#if ENABLE_XHDI

extern void ide_xhdi(void); /* idedrv.s */

#define XH_TARGET_RESERVED	0x80000000UL

static uint16_t xhdi_key[IDE_NUM_UNITS];
static uint16_t xhdi_lastkey;

static int16_t xhdi_unit(uint16_t major, uint16_t minor) {
	uint16_t unit = major - IDE_MAJOR_FIRST;
	if ((minor != 0) || (major < IDE_MAJOR_FIRST) || (unit >= IDE_NUM_UNITS) || !(ide_unitmap & (1 << unit)))
		return -1;
	return (int16_t)unit;
}

static int32_t xhdi_inqtarget(uint16_t major, uint16_t minor, uint32_t* blocksize, uint32_t* flags, char* name, uint16_t len) {
	int16_t unit = xhdi_unit(major, minor);
	if (unit < 0)
		return EUNDEV;
	if (blocksize)
		*blocksize = IDE_SECSIZE;
	if (flags)
		*flags = xhdi_key[unit] ? XH_TARGET_RESERVED : 0;
	if (name && len) {
		strncpy(name, ide_model[unit], len - 1);
		name[len - 1] = 0;
	}
	return E_OK;
}

static int32_t xhdi_reserve(uint16_t major, uint16_t minor, uint16_t reserve, uint16_t key) {
	int16_t unit = xhdi_unit(major, minor);
	if (unit < 0)
		return EUNDEV;
	if (reserve) {
		if (xhdi_key[unit])
			return EACCDN;
		if (++xhdi_lastkey == 0)
			xhdi_lastkey = 1;
		xhdi_key[unit] = xhdi_lastkey;
		return (int32_t)xhdi_lastkey;
	}
	if (key != xhdi_key[unit])
		return EACCDN;
	xhdi_key[unit] = 0;
	return E_OK;
}

static int32_t xhdi_unsupported(uint16_t major, uint16_t minor, uint16_t key) {
	int16_t unit = xhdi_unit(major, minor);
	if (unit < 0)
		return EUNDEV;
	if (xhdi_key[unit] && (key != xhdi_key[unit]))
		return EACCDN;
	return EINVFN;
}

static int32_t xhdi_lastaccess(uint16_t major, uint16_t minor, uint32_t* ms) {
	int16_t unit = xhdi_unit(major, minor);
	if (unit < 0)
		return EUNDEV;
	if (ms)
		*ms = (ticks_get() - ide_access[unit]) * 5;
	return E_OK;
}

static int32_t xhdi_reaccess(uint16_t major, uint16_t minor) {
	return (xhdi_unit(major, minor) < 0) ? EUNDEV : E_OK;
}

static int32_t xhdi_inqdev(uint16_t drv, uint16_t* major, uint16_t* minor, uint32_t* start, ide_bpb_t* bpb, uint32_t* blocks, char* partid) {
	ide_part_t* p;
	if ((drv >= NUM_DRIVES) || !(ide_drvmap & (1UL << drv)))
		return EDRIVE;
	p = &ide_part[drv];
	if (major)
		*major = IDE_MAJOR_FIRST + p->unit;
	if (minor)
		*minor = 0;
	if (start)
		*start = p->start;
	if (bpb) {
		if (p->bpb.recsiz == 0)
			ide_getbpb(drv);
		memcpy(bpb, &p->bpb, sizeof(ide_bpb_t));
	}
	if (blocks)
		*blocks = p->size;
	if (partid) {
		partid[0] = p->id[0];
		partid[1] = p->id[1];
		partid[2] = p->id[2];
		partid[3] = 0;
		/* hack: MagiC does not recognize 0x0D */
		if ((partid[0] == 0) && (partid[1] == 'D') && (partid[2] == 0x0c))
			partid[2] = 0x0b;
	}
	return E_OK;
}

static int32_t xhdi_inqdriver(uint16_t drv, char* name, char* version, char* company, uint16_t* ahdi, uint16_t* ipl) {
	if ((drv >= NUM_DRIVES) || !(ide_drvmap & (1UL << drv)))
		return EDRIVE;
	if (name)
		strcpy(name, "Raven");
	if (version)
		strcpy(version, "1.0");
	if (company)
		strcpy(company, "Anders Granlund");
	if (ahdi)
		*ahdi = ide_pun.version;
	if (ipl)
		*ipl = 5;
	return E_OK;
}

static int32_t xhdi_rw(uint16_t major, uint16_t minor, uint16_t rw, uint32_t recno, uint16_t count, uint8_t* buf) {
	int16_t unit = xhdi_unit(major, minor);
	int32_t rc;
	if (unit < 0)
		return EUNDEV;
	if ((recno > ide_size[unit]) || (count > (ide_size[unit] - recno)))
		return ESECNF;
	rc = ide_rw(rw & IDE_RW_WRITE, recno, count, buf, unit, ide_swap[unit]);
	if (!(rw & IDE_RW_WRITE))
		cache_flush();
	return rc;
}

static int32_t xhdi_capacity(uint16_t major, uint16_t minor, uint32_t* blocks, uint32_t* blocksize) {
	int16_t unit = xhdi_unit(major, minor);
	if (unit < 0)
		return EUNDEV;
	if (blocks)
		*blocks = ide_size[unit];
	if (blocksize)
		*blocksize = IDE_SECSIZE;
	return E_OK;
}

#define XW(o)		(*((uint16_t*)(a + (o))))
#define XL(o)		(*((uint32_t*)(a + (o))))
#define XP(t,o)		((t)XL(o))

int32_t xhdi_handler(uint8_t* a) {
	switch (XW(0)) {
		case 0:		/* XHGetVersion */
			return 0x0130;
		case 1:		/* XHInqTarget */
			return xhdi_inqtarget(XW(2), XW(4), XP(uint32_t*, 6), XP(uint32_t*, 10), XP(char*, 14), 33);
		case 2:		/* XHReserve */
			return xhdi_reserve(XW(2), XW(4), XW(6), XW(8));
		case 3:		/* XHLock */
		case 4:		/* XHStop */
		case 5:		/* XHEject */
			return xhdi_unsupported(XW(2), XW(4), XW(8));
		case 6:		/* XHDrvMap */
			return (int32_t)ide_drvmap;
		case 7:		/* XHInqDev */
			return xhdi_inqdev(XW(2), XP(uint16_t*, 4), XP(uint16_t*, 8), XP(uint32_t*, 12), XP(ide_bpb_t*, 16), NULL, NULL);
		case 8:		/* XHInqDriver */
			return xhdi_inqdriver(XW(2), XP(char*, 4), XP(char*, 8), XP(char*, 12), XP(uint16_t*, 16), XP(uint16_t*, 20));
		case 10:	/* XHReadWrite */
			return xhdi_rw(XW(2), XW(4), XW(6), XL(8), XW(12), XP(uint8_t*, 14));
		case 11:	/* XHInqTarget2 */
			return xhdi_inqtarget(XW(2), XW(4), XP(uint32_t*, 6), XP(uint32_t*, 10), XP(char*, 14), XW(18));
		case 12:	/* XHInqDev2 */
			return xhdi_inqdev(XW(2), XP(uint16_t*, 4), XP(uint16_t*, 8), XP(uint32_t*, 12), XP(ide_bpb_t*, 16), XP(uint32_t*, 20), XP(char*, 24));
		case 14:	/* XHGetCapacity */
			return xhdi_capacity(XW(2), XW(4), XP(uint32_t*, 6), XP(uint32_t*, 10));
		case 18:	/* XHLastAccess */
			return xhdi_lastaccess(XW(2), XW(4), XP(uint32_t*, 6));
		case 19:	/* XHReaccess */
			return xhdi_reaccess(XW(2), XW(4));
	}
	return EINVFN;
}

static void xhdi_uninstall(void) {
	uint32_t* jar = *((uint32_t**)0x5a0);
	for (; jar && (jar[0] != 0); jar += 2) {
		if ((jar[0] == C_XHDI) && (jar[1] == (uint32_t)ide_xhdi)) {
			while (1) {
				jar[0] = jar[2];
				jar[1] = jar[3];
				if (jar[0] == 0) {
					break;
				}
				jar += 2;
			}
			break;
		}
	}
}

static void xhdi_install(void) {
	Setcookie(C_XHDI, (uint32_t)ide_xhdi);
}

#else

int32_t xhdi_handler(uint8_t* a) {
	(void)a;
	return EINVFN;
}

static void xhdi_install(void) {
}

static void xhdi_uninstall(void) {
}

#endif

/*-------------------------------------------------------------------------------
 *
 *	public
 *
 *-----------------------------------------------------------------------------*/

bool IdeInit(void) {
#if ENABLE_IDE
	ide_ready = ide_init();
	return ide_ready;
#else
	return false;
#endif
}

bool IdeDriverPresent(void) {
	ide_pun_t* pun = *((ide_pun_t**)0x516);
	long cookie;

	/* AHDI */
	if (pun && (pun->cookie == 0x41484449UL) && (pun->cookie_ptr == &pun->cookie))
		return true;

	/* XHDI */
	if (Getcookie(C_XHDI, &cookie) == C_FOUND)
		return true;

	return false;
}

bool IdeTwisted(void) {
#if ENABLE_IDE
	uint16_t i;
	for (i = 0; i < IDE_NUM_IF; i++) {
		if (ide_if[i].present && ide_if[i].twisted)
			return true;
	}
#endif	
	return false;
}

bool InstallIde(void) {
#if ENABLE_IDE
	ide_pun_t* pun = *((ide_pun_t**)0x516);
	uint16_t maxsec;

	if (!ide_ready || ide_installed)
		return false;

	ide_scan();
	if (ide_drvmap == 0)
		return false;

	ide_pun.max_sect_siz = MAX_LOGSEC;
	maxsec = ide_login();
	if ((maxsec > IDE_SECSIZE) && !ide_bufl(maxsec)) {
		maxsec = IDE_SECSIZE;
		ide_pun.max_sect_siz = maxsec;
		ide_login();
	}

	ide_pun.max_sect_siz = maxsec;
	ide_pun_setup();

	ide_oldpun = pun;
	ide_oldbootdev = *_bootdev;
	*((ide_pun_t**)0x516) = &ide_pun;
	*_drvbits |= ide_drvmap;
	if (ide_drvmap & (1UL << 2)) {
		*_bootdev = 2;
	}
	ide_install_vectors();
	ide_installed = true;

	xhdi_install();

	/* we need a ptermres to happen for magic to pick up the new ide_bufl */
	if (ide_newbufl) {
		BASEPAGE* bp = (BASEPAGE*)Pexec(5, NULL, "", NULL);
		if ((int32_t)bp > 0) {
			bp->p_tbase = (char*)ide_dummy_ptermres_for_magic;
			Pexec(4, NULL, (char*)bp, NULL);
		}
	}
	return true;
#else
	return false;
#endif	
}

void UninstallIde(void) {
#if ENABLE_IDE
	ide_bcb_t** bufl = (ide_bcb_t**)0x4b2;
	ide_bcb_t* b;
	uint16_t i;

	if (!ide_installed)
		return;

	xhdi_uninstall();

	ide_remove_vectors();

	for (i = 0; i < 2; i++) {
		for (b = bufl[i]; b; b = b->link) {
			if ((b->drv >= 0) && (b->drv < NUM_DRIVES) && (ide_drvmap & (1UL << b->drv)))
				b->drv = -1;
		}
	}

	*_drvbits &= ~ide_drvmap;
	*_bootdev = ide_oldbootdev;
	*((ide_pun_t**)0x516) = ide_oldpun;
	ide_installed = false;
#endif	
}

bool IdeInstalled() {
	return ide_installed;
}

bool IdeBootsectorDriverPresent(void) {
#if ENABLE_IDE
	uint16_t* s = ide_sect;
	uint16_t i, j, sum;

	if (!ide_ready)
		return false;

	for (i = 0; i < IDE_NUM_UNITS; i++) {
		if ((ide_unitmap & (1 << i)) && (ide_rw(0, 0, 1, (uint8_t*)s, i, ide_swap[i]) == E_OK)) {
			for (j = 0, sum = 0; j < (IDE_SECSIZE / 2); j++)
				sum += s[j];
			if (sum == 0x1234)
				return true;
		}
	}
#endif	
	return false;
}

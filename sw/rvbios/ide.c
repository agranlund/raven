/*-------------------------------------------------------------------------------
 * Raven fallback IDE driver
 * (c) 2026 Anders Granlund
 *
 * Heavily derived from EmuTOS ide.c, disk.c, blkdev.c, etc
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

#include <mint/osbind.h>
#include <mint/sysvars.h>
#include <mint/cookie.h>
#include "rvbios.h"

#define ENABLE_IDE		(1)
#define ENABLE_XHDI 	(1 && ENABLE_IDE)
#define ENABLE_SCSIDRV 	(1 && ENABLE_IDE)

extern int16_t	ide_probe(volatile void* addr);					/* idedrv.s */
extern void		ide_delay_loop(uint32_t count);					/* idedrv.s */
extern void		ide_rdsec(volatile void* data, void* buf);		/* idedrv.s */
extern void		ide_rdsec_swap(volatile void* data, void* buf);	/* idedrv.s */
extern void		ide_wrsec(volatile void* data, void* buf);		/* idedrv.s */
extern void		ide_wrsec_swap(volatile void* data, void* buf);	/* idedrv.s */

#define E_OK			0L
#define ERROR			(-1L)
#define ESECNF			(-8L)
#define EWRITF			(-10L)
#define EREADF			(-11L)
#define E_CHNG			(-14L)
#define EUNDEV			(-15L)
#define EINVFN			(-32L)
#define ENHNDL			(-35L)
#define EACCDN			(-36L)
#define EIHNDL			(-37L)
#define EDRIVE			(-46L)

/*-------------------------------------------------------------------------------
 *
 *	hardware
 *
 *-----------------------------------------------------------------------------*/

#define NUM_IDE_INTERFACES	4
#define IDE_NUM_UNITS		(NUM_IDE_INTERFACES * 2)
#define IDE_SECSIZE			512
#define IDE_MAXSECS			128

struct IDE {
	uint32_t data;			/* ATA & ATAPI: data transfer */
	uint8_t filler04;
	uint8_t features;		/* ATA & ATAPI: Read: error / Write: features */
	uint8_t filler06[3];
	uint8_t sector_count;	/* ATAPI: Read: ATAPI Interrupt Reason Register / Write: unused */
	uint8_t filler0a[3];
	uint8_t sector_number;	/* ATAPI: reserved */
	uint8_t filler0e[3];
	uint8_t cylinder_low;	/* ATAPI: Byte Count Register (bits 0-7) */
	uint8_t filler12[3];
	uint8_t cylinder_high;	/* ATAPI: Byte Count Register (bits 8-15) */
	uint8_t filler16[3];
	uint8_t head;			/* ATAPI: Drive select */
	uint8_t filler1a[3];
	uint8_t command;		/* ATA & ATAPI: Read: status / Write: ATA command */
	uint8_t filler1e[27];
	uint8_t control;		/* ATA & ATAPI: Read: alternate status / Write: device control */
	uint8_t filler3a[6];
};

#define ide_interface								((volatile struct IDE *)0xfff00000UL)

#define IDE_WRITE_SECTOR_NUMBER_SECTOR_COUNT(i,a,b) { i->sector_number = a; i->sector_count = b; }
#define IDE_WRITE_CYLINDER_HIGH_CYLINDER_LOW(i,a) 	{ i->cylinder_high = (uint8_t)((a) >> 8); i->cylinder_low = (uint8_t)(a); }
#define IDE_WRITE_COMMAND_HEAD(i,a,b)				{ i->head = b; i->command = a; }
#define IDE_WRITE_CONTROL(i,a)						i->control = a
#define IDE_WRITE_HEAD(i,a)							i->head = a
#define IDE_READ_STATUS(i)							i->command
#define IDE_READ_ALT_STATUS(i)						i->control
#define IDE_READ_ERROR(i)							i->features
#define IDE_READ_SECTOR_NUMBER_SECTOR_COUNT(i)		(((uint16_t)i->sector_number << 8) | i->sector_count)
#define IDE_READ_CYLINDER_HIGH_CYLINDER_LOW(i)		(((uint16_t)i->cylinder_high << 8) | i->cylinder_low)

/* IDE defines */

#define IDE_CMD_IDENTIFY_DEVICE	0xec
#define IDE_CMD_READ_SECTOR		0x20
#define IDE_CMD_WRITE_SECTOR	0x30
#define IDE_CMD_ATAPI_PACKET	0xa0	/* ATAPI-only commands */
#define IDE_CMD_ATAPI_IDENTIFY	0xa1

#define IDE_MODE_LBA	(1 << 6)
#define IDE_DEVICE(n)	((n) << 4)

#define IDE_CONTROL_nIEN (1 << 1)
#define IDE_CONTROL_SRST (1 << 2)

#define IDE_STATUS_ERR	(1 << 0)
#define IDE_STATUS_DRQ	(1 << 3)
#define IDE_STATUS_DF	(1 << 5)
#define IDE_STATUS_DRDY	(1 << 6)
#define IDE_STATUS_BSY	(1 << 7)

/* rwabs mode bitmask, emutos RW_* */
#define IDE_RW_READ		0
#define IDE_RW_WRITE	1
#define IDE_RW_PHYS		8
#define IDE_RW_NOSWAP	128

/* interface/device info */

struct IFINFO {
	struct IFINFO_DEV {
		uint8_t type;
		uint8_t sense;			/* ATA: current sense condition on device */
		uint8_t packet_size;	/* ATAPI: packet size */
	} dev[2];
	volatile struct IDE *base_address;
	bool twisted_cable;
};

#define DEVTYPE_NONE	0				/* for 'type' */
#define DEVTYPE_UNKNOWN	1
#define DEVTYPE_ATA		2
#define DEVTYPE_ATAPI	3

#define INVALID_OPCODE	1				/* for 'sense' */
#define INVALID_SECTOR	2
#define INVALID_CDB		3
#define INVALID_LUN		4

#define ATAPI_MAX_BYTECOUNT	(127*512U)	/* largest multiple of 512 in uint16_t */

/* data returned by IDENTIFY DEVICE command */

struct IDENTIFY {
	uint16_t general_config;		/* ATAPI */
	uint16_t logical_cylinders;		/* for CHS mode only */
	uint16_t filler02;
	uint16_t logical_heads;			/* for CHS mode only */
	uint16_t filler04[2];
	uint16_t logical_spt;			/* for CHS mode only */
	uint16_t filler07[16];
	char firmware_revision[8];		/* also in ATAPI */
	char model_number[40];			/* also in ATAPI */
	uint16_t multiple_io_info;
	uint16_t filler30;
	uint16_t capabilities;
	uint16_t filler32[10];
	uint16_t numsecs_lba28[2];		/* number of sectors for LBA28 cmds */
	uint16_t filler3e[20];
	uint16_t cmds_supported[3];
	uint16_t filler55[15];
	uint16_t maxsec_lba48[4];		/* max sector number for LBA48 cmds */
	uint16_t filler68[152];
};

#define LBA_SUPPORTED	0x0200	/* in 'capabilities' field of IDENTIFY struct */

#define loopcount_1_msec	110000UL
#define DELAY_400NS			ide_delay_loop(delay400ns)
#define DELAY_5US			ide_delay_loop(delay5us)

/* timeouts, 200Hz ticks */
#define SHORT_TIMEOUT	20		/* 100ms */
#define XFER_TIMEOUT	600		/* 3 seconds for data xfer */
#define LONG_TIMEOUT	600		/* 3 seconds for reset */


#if ENABLE_IDE
static int16_t has_ide;
static struct IFINFO ifinfo[NUM_IDE_INTERFACES];
static uint32_t delay400ns;
static uint32_t delay5us;
static struct IDENTIFY identify;

static uint32_t ide_size[IDE_NUM_UNITS];
static uint32_t ide_access[IDE_NUM_UNITS];
static char ide_model[IDE_NUM_UNITS][41];
static uint8_t ide_swap[IDE_NUM_UNITS];
uint8_t ide_unitmap;

/*-------------------------------------------------------------------------------
 *	interface detection
 *-----------------------------------------------------------------------------*/

/* used by duplicate interface detection logic */
#define SECNUM_MAGIC	0xcc
#define SECCNT_MAGIC	0x33

/*
 * set a special value in the sector number/count registers of
 * device 0 in the specified interface
 */
static void set_interface_magic(volatile struct IDE *interface, int16_t ifnum) {
	uint8_t secnum = SECNUM_MAGIC + ifnum;
	uint8_t seccnt = SECCNT_MAGIC + ifnum;

	IDE_WRITE_HEAD(interface,IDE_DEVICE(0));
	DELAY_400NS;
	IDE_WRITE_SECTOR_NUMBER_SECTOR_COUNT(interface,secnum,seccnt);
}

/*
 * check for special value in the sector number/count
 * registers of device 0 in the specified interface
 *
 * returns 1 if OK, 0 otherwise
 */
static int check_interface_magic(volatile struct IDE *interface, int16_t ifnum) {
	uint16_t numcnt = ((uint16_t)(uint8_t)(SECNUM_MAGIC + ifnum) << 8) | (uint8_t)(SECCNT_MAGIC + ifnum);

	if (IDE_READ_SECTOR_NUMBER_SECTOR_COUNT(interface) == numcnt)
		return 1;

	return 0;
}

/*
 * check if an interface is a ghost by checking if it has
 * overwritten the magic number of a previous interface
 */
static int ide_interface_is_ghost(int16_t ifnum) {
	int i, bitmask;

	for (i = 0, bitmask = 1; i < ifnum; i++, bitmask <<= 1) {
		if (has_ide&bitmask) {
			/* check a previous interface against the magic of the current interface */
			volatile struct IDE *interface = ifinfo[i].base_address;
			if (check_interface_magic(interface, ifnum))
				return 1;
		}
	}
	return 0;
}

/* Enum to capture interface status during ide_interface_exists(). */
enum ide_if_status
{
	IDE_IF_NOTCHECKED,
	IDE_IF_NOTPRESENT,
	IDE_IF_ISGHOST,
	IDE_IF_PRESENT
};

/*
 * determine if a specific interface really exists, allowing for
 * incomplete hardware address decoding and twisted cables
 */
static int ide_interface_exists(int16_t ifnum, uint32_t timeout) {
	volatile struct IDE *regular_iface = ifinfo[ifnum].base_address;
	volatile struct IDE *twisted_iface = (volatile struct IDE *)(((uint32_t)ifinfo[ifnum].base_address)-1);
	enum ide_if_status regular_iface_status = IDE_IF_NOTCHECKED;
	enum ide_if_status twisted_iface_status = IDE_IF_NOTPRESENT;
	bool allow_twisted = ide_probe(&twisted_iface->control) ? true : false;

	IDE_WRITE_CONTROL(regular_iface,IDE_CONTROL_nIEN);/* no interrupts please */
	if (allow_twisted) {
		/* Registers for potential "twisted" interface are accessible. */
		IDE_WRITE_CONTROL(twisted_iface,IDE_CONTROL_nIEN);/* no interrupts please */
		twisted_iface_status = IDE_IF_NOTCHECKED;
	}

	DELAY_400NS;
	do {
		/* Check BSY on regular interface. */
		if ((IDE_READ_ALT_STATUS(regular_iface) & IDE_STATUS_BSY) == 0) {
			/* Check it exists by setting and reading back magic number. */
			set_interface_magic(regular_iface, ifnum);
			if (check_interface_magic(regular_iface, ifnum)) {
				ifinfo[ifnum].twisted_cable = false;
				regular_iface_status = IDE_IF_PRESENT;
				/* Check that it is not a ghost interface. */
				if ((ifnum > 0) && ide_interface_is_ghost(ifnum)) {
					regular_iface_status = IDE_IF_ISGHOST;
				}
				break;
			} else {
				regular_iface_status = IDE_IF_NOTPRESENT;
			}
		}

		/* Check BSY on twisted interface. */
		if (allow_twisted && ((IDE_READ_ALT_STATUS(twisted_iface) & IDE_STATUS_BSY) == 0)) {
			/* Check it exists by setting and reading back magic number. */
			set_interface_magic(twisted_iface, ifnum);
			if (check_interface_magic(twisted_iface, ifnum)) {
				ifinfo[ifnum].base_address = twisted_iface;
				ifinfo[ifnum].twisted_cable = true;
				twisted_iface_status = IDE_IF_PRESENT;
				/* Check that it is not a ghost interface. */
				if ((ifnum > 0) && ide_interface_is_ghost(ifnum)) {
					twisted_iface_status = IDE_IF_ISGHOST;
				}
				break;
			} else {
				twisted_iface_status = IDE_IF_NOTPRESENT;
			}
		}
	} while ((ticks_get() < timeout) &&
			 ((regular_iface_status == IDE_IF_NOTCHECKED) || (twisted_iface_status == IDE_IF_NOTCHECKED)));

	return (regular_iface_status == IDE_IF_PRESENT) || (twisted_iface_status == IDE_IF_PRESENT);
}

/*-------------------------------------------------------------------------------
 *	device detection
 *-----------------------------------------------------------------------------*/

/*
 * return the type of device on the IDE bus
 */
static uint16_t ide_device_type(int16_t dev) {
	int16_t ifnum;
	uint16_t type;

	ifnum = dev / 2;/* i.e. primary IDE, secondary IDE, ... */
	dev &= 1;		/* 0 or 1 */

	if (!(has_ide & (1<<ifnum)))	/* interface does not exist */
		return DEVTYPE_NONE;

	type = ifinfo[ifnum].dev[dev].type;

	if ((type == DEVTYPE_ATA) || (type == DEVTYPE_ATAPI))
		return type;

	return DEVTYPE_NONE;
}

static int wait_for_not_BSY(volatile struct IDE *interface,uint32_t timeout);
static int ide_select_device(volatile struct IDE *interface,uint16_t dev);
static uint16_t get_start_count(volatile struct IDE *interface);
static void set_start_count(volatile struct IDE *interface,uint8_t sector,uint8_t count);

/*
 * the following routines for device type detection are adapted
 * from Hale Landis's public domain ATA driver, MINDRVR.
 */
static int wait_for_not_BSY_and_DRDY(volatile struct IDE *interface,uint32_t timeout) {
	uint32_t next = ticks_get() + timeout;

	DELAY_400NS;
	while(ticks_get() < next) {
		if ((IDE_READ_ALT_STATUS(interface) & (IDE_STATUS_BSY|IDE_STATUS_DRDY)) == IDE_STATUS_DRDY)
			return 0;
	}

	return 1;
}

static void ide_reset(uint16_t ifnum) {
	struct IFINFO *info = ifinfo + ifnum;
	volatile struct IDE *interface = info->base_address;

	/* set, then reset, the soft reset bit */
	IDE_WRITE_CONTROL(interface,(IDE_CONTROL_SRST|IDE_CONTROL_nIEN));
	DELAY_5US;
	IDE_WRITE_CONTROL(interface,IDE_CONTROL_nIEN);
	DELAY_400NS;

	/* if at least one device exists, wait for it to clear BSY and set DRDY */
	if ((info->dev[0].type != DEVTYPE_NONE)
	 || (info->dev[1].type != DEVTYPE_NONE))
		wait_for_not_BSY_and_DRDY(interface,LONG_TIMEOUT);
}

static uint8_t ide_decode_type(uint8_t status,uint16_t signature) {
	if (signature == 0xeb14)	/* PATAPI */
		return DEVTYPE_ATAPI;
	if (signature == 0x9669)	/* SATAPI */
		return DEVTYPE_ATAPI;

	if (status == 0)
		return DEVTYPE_UNKNOWN;

	if (signature == 0x0000)	/* PATA */
		return DEVTYPE_ATA;
	if (signature == 0xc33c)	/* SATA */
		return DEVTYPE_ATA;

	return DEVTYPE_UNKNOWN;
}

static void ide_detect_devices(uint16_t ifnum) {
	volatile struct IDE *interface = ifinfo[ifnum].base_address;
	struct IFINFO *info = ifinfo + ifnum;
	uint8_t status;
	uint16_t signature;
	int i;

	IDE_WRITE_CONTROL(interface,IDE_CONTROL_nIEN);	/* no interrupts please */

	/*
	 * initial check for devices
	 * by itself this is not sufficient to detect device 1, since device 0
	 * might respond for it. the recheck below handles that.
	 */
	for (i = 0; i < 2; i++) {
		ide_select_device(interface,i);
		set_start_count(interface,0xaa,0x55);
		set_start_count(interface,0x55,0xaa);
		set_start_count(interface,0xaa,0x55);
		if (get_start_count(interface) == 0xaa55)
			info->dev[i].type = DEVTYPE_UNKNOWN;
		else
			info->dev[i].type = DEVTYPE_NONE;
		info->dev[i].sense = 0;
	}

	/* recheck after soft reset, also detect ata/atapi */
	ide_select_device(interface,0);
	ide_reset(ifnum);

	for (i = 0; i < 2; i++) {
		ide_select_device(interface,i);
		if (get_start_count(interface) == 0x0101) {
			status = IDE_READ_STATUS(interface);
			signature = IDE_READ_CYLINDER_HIGH_CYLINDER_LOW(interface);
			info->dev[i].type = ide_decode_type(status,signature);
		}
	}
}

/*-------------------------------------------------------------------------------
 *	PIO data transfer
 *-----------------------------------------------------------------------------*/

/*
 * wait for access to IDE registers
 */
static int wait_for_not_BSY(volatile struct IDE *interface,uint32_t timeout) {
	uint32_t next = ticks_get() + timeout;

	DELAY_400NS;
	while(ticks_get() < next) {
		if ((IDE_READ_ALT_STATUS(interface) & IDE_STATUS_BSY) == 0)
			return 0;
	}

	return 1;
}

static int wait_for_not_BSY_not_DRQ(volatile struct IDE *interface,uint32_t timeout) {
	uint32_t next = ticks_get() + timeout;

	DELAY_400NS;
	while(ticks_get() < next) {
		if ((IDE_READ_ALT_STATUS(interface) & (IDE_STATUS_BSY|IDE_STATUS_DRQ)) == 0)
			return 0;
	}

	return 1;
}

/*
 * select device in IDE registers
 */
static int ide_select_device(volatile struct IDE *interface,uint16_t dev) {
	if (wait_for_not_BSY_not_DRQ(interface,SHORT_TIMEOUT))
		return -1;

	IDE_WRITE_HEAD(interface,IDE_DEVICE(dev));

	if (wait_for_not_BSY_not_DRQ(interface,SHORT_TIMEOUT))
		return -1;

	return 0;
}

/*
 * get sector number / sector count IDE registers
 */
static uint16_t get_start_count(volatile struct IDE *interface) {
	wait_for_not_BSY_not_DRQ(interface,SHORT_TIMEOUT);
	return IDE_READ_SECTOR_NUMBER_SECTOR_COUNT(interface);
}

/*
 * set sector number / sector count IDE registers
 */
static void set_start_count(volatile struct IDE *interface,uint8_t sector,uint8_t count) {
	wait_for_not_BSY_not_DRQ(interface,SHORT_TIMEOUT);
	IDE_WRITE_SECTOR_NUMBER_SECTOR_COUNT(interface,sector,count);
}

/*
 * set cylinder high / cylinder low IDE registers
 */
static void set_cylinder(volatile struct IDE *interface,uint16_t cylinder) {
	wait_for_not_BSY_not_DRQ(interface,SHORT_TIMEOUT);
	IDE_WRITE_CYLINDER_HIGH_CYLINDER_LOW(interface,cylinder);
}

/*
 * set command / head IDE registers
 */
static void set_command_head(volatile struct IDE *interface,uint8_t cmd,uint8_t head) {
	wait_for_not_BSY_not_DRQ(interface,SHORT_TIMEOUT);
	IDE_WRITE_COMMAND_HEAD(interface,cmd,head);
}

/*
 * set device / command / sector start / count / LBA mode in IDE registers
 */
static void ide_rw_start(uint16_t ifnum,uint16_t dev,uint32_t sector,uint16_t count,uint8_t cmd) {
	volatile struct IDE *interface = ifinfo[ifnum].base_address;

	set_start_count(interface,(uint8_t)sector,(uint8_t)count);
	set_cylinder(interface,(uint16_t)((sector & 0xffff00UL) >> 8));
	set_command_head(interface,cmd,IDE_MODE_LBA|IDE_DEVICE(dev)|(uint8_t)((sector>>24)&0x0f));
}

/*
 * get data from IDE device
 */
static void ide_get_data(volatile struct IDE *interface,uint8_t *buffer,uint32_t bufferlen,bool need_byteswap) {
	uint8_t *end = buffer + (bufferlen & ~(uint32_t)(IDE_SECSIZE-1));
	uint16_t *p2;
	uint16_t *end2 = (uint16_t *)(buffer + bufferlen);

	for (; buffer < end; buffer += IDE_SECSIZE) {
		if (need_byteswap)
			ide_rdsec_swap(&interface->data, buffer);
		else
			ide_rdsec(&interface->data, buffer);
	}

	/* transfer remainder 2 bytes at a time */
	p2 = (uint16_t *)buffer;
	while (p2 < end2) {
		uint16_t temp = *(volatile uint16_t *)&interface->data;
		if (need_byteswap)
			temp = (temp << 8) | (temp >> 8);
		*p2++ = temp;
	}
}

/*
 * read from the IDE device
 */
static int32_t ide_read(uint8_t cmd,uint16_t ifnum,uint16_t dev,uint32_t sector,uint16_t count,uint8_t *buffer,bool need_byteswap) {
	volatile struct IDE *interface = ifinfo[ifnum].base_address;
	struct IFINFO *info = ifinfo + ifnum;
	uint8_t status1, status2;
	int32_t rc = 0L;

	if (ide_select_device(interface,dev) < 0)
		return EREADF;

	ide_rw_start(ifnum,dev,sector,count,cmd);

	/*
	 * each iteration of this loop handles one DRQ block
	 */
	while (count > 0)
	{
		if (wait_for_not_BSY(interface,XFER_TIMEOUT))
			return EREADF;

		status1 = IDE_READ_ALT_STATUS(interface);/* alternate status, ignore */
		status1 = IDE_READ_STATUS(interface);	 /* status, clear pending interrupt */

		rc = E_OK;
		if (status1 & IDE_STATUS_DRQ) {
			if (info->twisted_cable) {
				ide_get_data((volatile struct IDE *)(((uint32_t)interface)+1),buffer,IDE_SECSIZE,need_byteswap);
			} else {
				ide_get_data(interface,buffer,IDE_SECSIZE,need_byteswap);
			}
		} else {
			rc = EREADF;
		}
		if (status1 & (IDE_STATUS_DF | IDE_STATUS_ERR))
			rc = EREADF;

		if (rc)
			break;

		buffer += IDE_SECSIZE;
		count--;
	}

	if (wait_for_not_BSY(interface,SHORT_TIMEOUT))
		return EREADF;

	status2 = IDE_READ_ALT_STATUS(interface);	/* alternate status, ignore */
	status2 = IDE_READ_STATUS(interface);		/* status, clear pending interrupt */

	if (status2 & (IDE_STATUS_BSY|IDE_STATUS_DF|IDE_STATUS_DRQ|IDE_STATUS_ERR))
		rc = EREADF;

	return rc;
}

/*
 * send data to IDE device
 */
static void ide_put_data(volatile struct IDE *interface,uint8_t *buffer,uint32_t bufferlen,bool need_byteswap) {
	uint8_t *end = buffer + (bufferlen & ~(uint32_t)(IDE_SECSIZE-1));
	uint16_t *p2;
	uint16_t *end2 = (uint16_t *)(buffer + bufferlen);

	for (; buffer < end; buffer += IDE_SECSIZE) {
		if (need_byteswap)
			ide_wrsec_swap(&interface->data, buffer);
		else
			ide_wrsec(&interface->data, buffer);
	}

	/* transfer remainder 2 bytes at a time */
	p2 = (uint16_t *)buffer;
	while (p2 < end2) {
		uint16_t temp = *p2++;
		if (need_byteswap)
			temp = (temp << 8) | (temp >> 8);
		*(volatile uint16_t *)&interface->data = temp;
	}
}

/*
 * write to the IDE device
 */
static int32_t ide_write(uint8_t cmd,uint16_t ifnum,uint16_t dev,uint32_t sector,uint16_t count,uint8_t *buffer,bool need_byteswap) {
	volatile struct IDE *interface = ifinfo[ifnum].base_address;
	struct IFINFO *info = ifinfo + ifnum;
	uint8_t status1, status2;
	int32_t rc = 0L;

	if (ide_select_device(interface,dev) < 0)
		return EWRITF;

	ide_rw_start(ifnum,dev,sector,count,cmd);

	if (wait_for_not_BSY(interface,SHORT_TIMEOUT))
		return EWRITF;

	/*
	 * each iteration of this loop handles one DRQ block
	 */
	while (count > 0)
	{
		rc = E_OK;
		status1 = IDE_READ_STATUS(interface);	 /* status, clear pending interrupt */
		if (status1 & IDE_STATUS_DRQ) {
			if (info->twisted_cable) {
				ide_put_data((volatile struct IDE *)(((uint32_t)interface)+1),buffer,IDE_SECSIZE,need_byteswap);
			} else {
				ide_put_data(interface,buffer,IDE_SECSIZE,need_byteswap);
			}
		} else {
			rc = EWRITF;
		}
		if (status1 & (IDE_STATUS_DF|IDE_STATUS_ERR))
			rc = EWRITF;

		if (wait_for_not_BSY(interface,XFER_TIMEOUT))	/* while device processes data */
			return EWRITF;

		if (rc)
			break;

		buffer += IDE_SECSIZE;
		count--;
	}

	status2 = IDE_READ_ALT_STATUS(interface);	/* alternate status (ignore) */
	status2 = IDE_READ_STATUS(interface);		/* status, clear pending interrupt */
	if (status2 & (IDE_STATUS_BSY|IDE_STATUS_DF|IDE_STATUS_DRQ|IDE_STATUS_ERR))
		rc = EWRITF;

	return rc;
}

static int32_t ide_rw(int16_t rw, uint32_t sector, uint32_t count, uint8_t* buf, int16_t dev, bool need_byteswap) {
	int16_t unit = dev;
	uint16_t ifnum;

	if ((dev < 0) || (dev >= IDE_NUM_UNITS) || (ide_device_type(dev) != DEVTYPE_ATA))
		return EUNDEV;

	ifnum = dev / 2;/* i.e. primary IDE, secondary IDE, ... */
	dev &= 1;		/* 0 or 1 */

	while (count > 0) {
		uint16_t numsecs = (count > IDE_MAXSECS) ? IDE_MAXSECS : (uint16_t)count;
		int32_t ret;

		/* lba28 only */
		if ((sector + numsecs) > 0x10000000UL)
			return rw ? EWRITF : EREADF;

		ret = rw ? ide_write(IDE_CMD_WRITE_SECTOR,ifnum,dev,sector,numsecs,buf,need_byteswap)
				 : ide_read(IDE_CMD_READ_SECTOR,ifnum,dev,sector,numsecs,buf,need_byteswap);
		if (ret < 0)
			return ret;

		buf += ((uint32_t)numsecs * IDE_SECSIZE);
		sector += numsecs;
		count -= numsecs;
	}

	ide_access[unit] = ticks_get();
	return E_OK;
}

static int32_t ata_identify(int16_t dev) {
	uint16_t ifnum, ifdev;

	ifnum = dev / 2;	/* i.e. primary IDE, secondary IDE, ... */
	ifdev = dev & 1;	/* 0 or 1 */

	/* with twisted cable the response of IDENTIFY_DEVICE will be byte-swapped */
	if (ide_device_type(dev) != DEVTYPE_ATA)
		return EUNDEV;

	return ide_read(IDE_CMD_IDENTIFY_DEVICE,ifnum,ifdev,0L,1,(uint8_t *)&identify,ifinfo[ifnum].twisted_cable);
}

/*
 * check for the presence of an ATAPI device on the IDE bus
 */
static int32_t atapi_identify(int16_t dev) {
	int32_t ret;
	uint16_t ifnum, ifdev;

	ifnum = dev / 2;	/* i.e. primary IDE, secondary IDE, ... */
	ifdev = dev & 1;	/* 0 or 1 */

	/* with twisted cable the response of IDENTIFY_DEVICE will be byte-swapped */
	if (ide_device_type(dev) == DEVTYPE_ATAPI)
		ret = ide_read(IDE_CMD_ATAPI_IDENTIFY,ifnum,ifdev,0L,1,(uint8_t *)&identify,ifinfo[ifnum].twisted_cable);
	else
		ret = EUNDEV;

	if ((ret >= 0) && ((identify.general_config & 0xc000) != 0x8000))
		ret = EUNDEV;	/* conflicting protocol */

	return ret;
}

static void set_packet_size(int16_t dev,uint16_t config) {
	uint16_t ifnum;
	uint8_t size;

	ifnum = dev / 2;	/* i.e. primary IDE, secondary IDE, ... */
	dev &= 1;			/* 0 or 1 */

	size = (config & 0x03) ? 16 : 12;

	ifinfo[ifnum].dev[dev].packet_size = size;
}

/*-------------------------------------------------------------------------------
 *	init
 *-----------------------------------------------------------------------------*/

static bool detect_ide(void) {
	int i, bitmask;

	for (i = 0; i < NUM_IDE_INTERFACES; i++)
	{
		/* initialize base addresses for IDE interface */
		ifinfo[i].base_address = ide_interface + i;
		ifinfo[i].twisted_cable = false;
		ifinfo[i].dev[0].type = ifinfo[i].dev[1].type = DEVTYPE_NONE;
		ifinfo[i].dev[0].sense = ifinfo[i].dev[1].sense = 0;
	}

	/*
	 * see if the IDE registers for possible interfaces are accessible.
	 * note that we may detect multiple interfaces if the IDE adaptor has
	 * incomplete address decoding.  this is resolved later in ide_init().
	 */
	for (i = 0, bitmask = 1, has_ide = 0; i < NUM_IDE_INTERFACES; i++, bitmask <<= 1)
	{
		if (ide_probe(&ifinfo[i].base_address->command))
			has_ide |= bitmask;
	}

	return has_ide ? true : false;
}

static bool ide_init(void) {
	uint32_t timeout;
	int i, bitmask;

	delay400ns = loopcount_1_msec / 2500;
	delay5us = loopcount_1_msec / 200;

	ide_unitmap = 0;
	if (!detect_ide())
		return false;

	/* Reject 'ghost' interfaces & detect twisted cables.
	 * We wait a max time for BSY to drop on all IDE interface
	 * since this is called during initialisation, which can be
	 * invoked by power-on/reset.
	 */
	timeout = ticks_get() + LONG_TIMEOUT;
	for (i = 0, bitmask = 1; i < NUM_IDE_INTERFACES; i++, bitmask <<= 1)
		if (has_ide&bitmask)
			if (!ide_interface_exists(i, timeout))
				has_ide &= ~bitmask;

	/* detect devices */
	for (i = 0, bitmask = 1; i < NUM_IDE_INTERFACES; i++, bitmask <<= 1)
		if (has_ide&bitmask)
			ide_detect_devices(i);

	/* no support for chs-only drives */
	for (i = 0; i < IDE_NUM_UNITS; i++) {
		ide_size[i] = 0;
		if (ata_identify(i) == E_OK) {
			if (identify.capabilities & LBA_SUPPORTED) {
				char* m = ide_model[i];
				int16_t j;
				ide_size[i] = ((uint32_t)identify.numsecs_lba28[1] << 16) | identify.numsecs_lba28[0];
				memcpy(m, identify.model_number, 40);
				for (j = 40; (j > 0) && (m[j - 1] == ' '); j--);
				m[j] = 0;
				ide_unitmap |= (1 << i);
			} else {
				ifinfo[i / 2].dev[i & 1].type = DEVTYPE_NONE;
			}
		}
	}

	/* set packet size for all ATAPI devices */
	for (i = 0; i < IDE_NUM_UNITS; i++)
		if (atapi_identify(i) == 0)
			set_packet_size(i,identify.general_config);

	for (i = 0; i < IDE_NUM_UNITS; i++)
		if (ide_device_type(i) != DEVTYPE_NONE)
			return true;

	return false;
}

/*-------------------------------------------------------------------------------
 *
 *	partitions
 *
 *-----------------------------------------------------------------------------*/

#define NUM_DRIVES		16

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

/* gpt, same subset as emutos: 128 byte entries, 32bit lba, no crc check */
#define GPT_MBR_TYPE	0xee
#define GPT_TABLE_LBA	72
#define GPT_ENTRIES		80
#define GPT_ENTRY_SIZE	84
#define GPTE_SIZE		128
#define GPTE_FIRST		32
#define GPTE_LAST		40
#define GPTE_ATTR		48
#define GPTE_HIDDEN		0x02

static const uint8_t ide_gpt_types[2][16 + 3] = {
	{ 0xfe,0x5a,0x4e,0x73,0x1a,0xf6,0xe6,0x11,0xbc,0x64,0x92,0x36,0x1f,0x00,0x26,0x71, 'B','G','M' },
	{ 0xa2,0xa0,0xd0,0xeb,0xe5,0xb9,0x33,0x44,0x87,0xc0,0x68,0xb6,0xb7,0x26,0x99,0xc7, 0,'D',0x0e },
};

static int16_t ide_scan_gpt(uint16_t unit) {
	uint8_t* x = (uint8_t*)ide_sect2;
	uint32_t lba, n, i, first, last;
	uint16_t t;

	if (ide_rw(0, 1, 1, x, unit, ide_swap[unit]) != E_OK)
		return 0;
	if (memcmp(x, "EFI PART", 8) != 0)
		return 0;
	if (RD_LE32(x + GPT_ENTRY_SIZE) != GPTE_SIZE)
		return 0;
	if (RD_LE32(x + GPT_TABLE_LBA + 4) != 0)
		return 0;
	lba = RD_LE32(x + GPT_TABLE_LBA);
	n = RD_LE32(x + GPT_ENTRIES);

	for (i = 0; i < n; i++) {
		uint8_t* e = x + (i % (IDE_SECSIZE / GPTE_SIZE)) * GPTE_SIZE;
		if (e == x) {
			if (ide_rw(0, lba++, 1, x, unit, ide_swap[unit]) != E_OK)
				return 0;
		}
		for (t = 0; t < 2; t++) {
			if (memcmp(e, ide_gpt_types[t], 16) == 0)
				break;
		}
		if (t >= 2)
			continue;
		if (e[GPTE_ATTR] & GPTE_HIDDEN)
			continue;
		if ((RD_LE32(e + GPTE_FIRST + 4) != 0) || (RD_LE32(e + GPTE_LAST + 4) != 0))
			continue;
		first = RD_LE32(e + GPTE_FIRST);
		last = RD_LE32(e + GPTE_LAST);
		if (ide_add_part(unit, &ide_gpt_types[t][16], first, last - first + 1) < 0)
			return -1;
	}
	return 1;
}

static int16_t ide_scan_mbr(uint16_t unit) {
	uint8_t* s = (uint8_t*)ide_sect;
	uint32_t offs = 0;
	uint32_t first = 0;
	uint32_t next;
	uint16_t i;

	if (s[MBR_ENTRY + MBR_TYPE] == GPT_MBR_TYPE)
		return ide_scan_gpt(unit);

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
		if (ide_unitmap & (1 << unit))
			ide_scan_unit(unit);
	}
}
#endif /* ENABLE_IDE */

/*-------------------------------------------------------------------------------
 *
 *	driver
 *
 *-----------------------------------------------------------------------------*/

extern void		ide_install_vectors(void);				/* idedrv.s */
extern void		ide_remove_vectors(void);				/* idedrv.s */
extern int32_t	ide_critic(int16_t err, int16_t dev);	/* idedrv.s */
extern void		ide_dummy_ptermres_for_magic(void);		/* idedrv.s */

#define CRITIC_RETRY	0x00010000L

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

#if ENABLE_IDE
static ide_pun_t ide_pun;
static ide_pun_t* ide_oldpun;
static int16_t ide_oldbootdev;
static bool ide_ready;
static bool ide_inited;
static bool ide_installed;
static bool ide_newbufl;
static uint16_t ide_bufl_size;
static uint16_t ide_bufl_count;
static uint8_t** ide_bufl_old;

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
	_BCB** bufl = (_BCB**)_bufl;
	_BCB* b;
	uint8_t* mem;
	uint8_t** old;
	uint16_t i, n;

	/* magic adopts the buffers permanently, so this also covers a reinstall */
	if (size <= ide_bufl_size)
		return true;

	for (i = 0, n = 0; i < 2; i++) {
		for (b = bufl[i]; b; b = b->b_link)
			n++;
	}

	/* magic has empty _bufl and expects us to allocate */
	/* one which it will adopt on a Ptermres */
	if (n == 0) {
		mem = (uint8_t*)Malloc(4UL * (sizeof(_BCB) + size));
		if ((mem == NULL) || ((int32_t)mem < 0))
			return false;
		for (i = 0; i < 4; i++) {
			b = (_BCB*)mem;
			mem += sizeof(_BCB);
			b->b_link = bufl[i >> 1];
			b->b_bufdrv = -1;
			b->b_buftyp = 0;
			b->b_bufrec = 0;
			b->b_dirty = 0;
			b->b_dmd = NULL;
			b->b_bufr = (char*)mem;
			mem += size;
			bufl[i >> 1] = b;
		}
		ide_newbufl = true;
		ide_bufl_size = size;
		return true;
	}

	/* keep the original buffer pointers so uninstall can put them back */
	mem = (uint8_t*)Malloc((uint32_t)n * (sizeof(uint8_t*) + size));
	if ((mem == NULL) || ((int32_t)mem < 0))
		return false;

	old = (uint8_t**)mem;
	mem += (uint32_t)n * sizeof(uint8_t*);
	ide_bufl_old = old;
	ide_bufl_count = n;
	ide_bufl_size = size;

	for (i = 0; i < 2; i++) {
		for (b = bufl[i]; b; b = b->b_link) {
			*old++ = (uint8_t*)b->b_bufr;
			b->b_bufr = (char*)mem;
			b->b_bufdrv = -1;
			b->b_dirty = 0;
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
#endif /* ENABLE_IDE */

/*-------------------------------------------------------------------------------
 *
 *	XHDI
 *
 *-----------------------------------------------------------------------------*/

#if ENABLE_XHDI

#define DRIVER_NAME                 "Raven"
#define DRIVER_NAME_MAXLENGTH       17
#define DRIVER_COMPANY              "Anders Granlund"
#define DRIVER_COMPANY_MAXLENGTH    17
#define DRIVER_VERSION              "1.1"
#define DRIVER_VERSION_MAXLENGTH    7
#define MAX_IPL                     5

extern void ide_xhdi(void); /* idedrv.s */

#define XHGETVERSION    0
#define XHINQTARGET     1
#define XHRESERVE       2
#define XHLOCK          3
#define XHSTOP          4
#define XHEJECT         5
#define XHDRVMAP        6
#define XHINQDEV        7
#define XHINQDRIVER     8
#define XHNEWCOOKIE     9
#define XHREADWRITE     10
#define XHINQTARGET2    11
#define XHINQDEV2       12
#define XHDRIVERSPECIAL 13
#define XHGETCAPACITY   14
#define XHMEDIUMCHANGED 15
#define XHMINTINFO      16
#define XHDOSLIMITS     17
#define XHLASTACCESS    18
#define XHREACCESS      19

#define XH_TARGET_RESERVED	0x80000000UL

#define XH_DL_SECSIZ    0
#define XH_DL_MINFAT    1
#define XH_DL_MAXFAT    2
#define XH_DL_MINSPC    3
#define XH_DL_MAXSPC    4
#define XH_DL_CLUSTS    5
#define XH_DL_MAXSEC    6
#define XH_DL_DRIVES    7
#define XH_DL_CLSIZB    8
#define XH_DL_RDLEN     9
#define XH_DL_CLUSTS12  12
#define XH_DL_CLUSTS32  13
#define XH_DL_BFLAGS    14


/* limits returned by XHDOSLimits(), matching what ide_getbpb() accepts */
#define XHDI_MAXSECS	(MAX_FAT16_CL * (MAX_CLUSTER / IDE_SECSIZE))
#define XHDI_MAXRDLEN	0xFFF0UL

typedef int32_t cdecl (*XHDI_HANDLER)(uint16_t opcode, ...);
static XHDI_HANDLER next_handler; /* Next handler installed by XHNewCookie() */

static uint16_t xhdi_key[IDE_NUM_UNITS];
static uint16_t xhdi_lastkey;

static bool disk_valid_major(uint16_t major) {
	uint16_t unit = major - IDE_MAJOR_FIRST;
	return ((major >= IDE_MAJOR_FIRST) && (unit < IDE_NUM_UNITS) && (ide_unitmap & (1 << unit))) ? true : false;
}

static bool xhdi_valid_drive(uint16_t drv) {
	return ((drv < NUM_DRIVES) && (ide_drvmap & (1UL << drv))) ? true : false;
}

static void xhdi_strlcpy(char* dst, const char* src, uint16_t len) {
	if (len) {
		strncpy(dst, src, len - 1);
		dst[len - 1] = 0;
	}
}

static uint16_t XHGetVersion(void) {
	uint16_t version = 0x130;

	if (next_handler) {
		uint16_t next_version = (uint16_t)next_handler(XHGETVERSION);
		if (next_version < version)
			version = next_version;
	}

	return version;
}

static uint32_t XHDrvMap(void) {
	uint32_t drvmap = ide_drvmap;

	if (next_handler)
		drvmap |= next_handler(XHDRVMAP);

	return drvmap;
}

static int32_t XHNewCookie(uint32_t newcookie) {
	if (next_handler)
		return next_handler(XHNEWCOOKIE, newcookie);

	next_handler = (XHDI_HANDLER)newcookie;

	return E_OK;
}

static int32_t XHInqDev2(uint16_t drv, uint16_t* major, uint16_t* minor, uint32_t* start,
						 ide_bpb_t* bpb, uint32_t* blocks, char* partid) {
	ide_part_t* p;

	if (!xhdi_valid_drive(drv)) {
		/* not our drive */
		if (next_handler) {
			return next_handler(XHINQDEV2, drv, major, minor, start, bpb, blocks, partid);
		} else {
			return EDRIVE;
		}
	}

	p = &ide_part[drv];

	if (major)
		*major = IDE_MAJOR_FIRST + p->unit;
	if (minor)
		*minor = 0;

	/* unlike emutos, start 0 is not EDRVNR: it is a valid unpartitioned disk */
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

static int32_t XHInqDev(uint16_t drv, uint16_t* major, uint16_t* minor, uint32_t* start, ide_bpb_t* bpb) {
	if (!xhdi_valid_drive(drv)) {
		/* not our drive */
		if (next_handler) {
			return next_handler(XHINQDEV, drv, major, minor, start, bpb);
		}
		/* if there is no next_handler, and it's not our drive,
		 * the XHInqDev2 call below will return EDRIVE
		 */
	}

	return XHInqDev2(drv, major, minor, start, bpb, NULL, NULL);
}

static int32_t XHReserve(uint16_t major, uint16_t minor, uint16_t do_reserve, uint16_t key) {
	uint16_t unit;

	if (!disk_valid_major(major)) {
		if (next_handler) {
			return next_handler(XHRESERVE, major, minor, do_reserve, key);
		} else {
			return EUNDEV;
		}
	}

	if (minor != 0)
		return EUNDEV;

	unit = major - IDE_MAJOR_FIRST;

	if (do_reserve) {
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

/* lock/stop/eject: fixed, non-removable disks */
static int32_t xhdi_not_removable(uint16_t major, uint16_t minor, uint16_t key) {
	uint16_t unit;

	if (minor != 0)
		return EUNDEV;

	unit = major - IDE_MAJOR_FIRST;
	if (xhdi_key[unit] && (key != xhdi_key[unit]))
		return EACCDN;

	return EINVFN;
}

static int32_t XHLock(uint16_t major, uint16_t minor, uint16_t do_lock, uint16_t key) {
	if (!disk_valid_major(major)) {
		if (next_handler) {
			return next_handler(XHLOCK, major, minor, do_lock, key);
		} else {
			return EUNDEV;
		}
	}

	return xhdi_not_removable(major, minor, key);
}

static int32_t XHStop(uint16_t major, uint16_t minor, uint16_t do_stop, uint16_t key) {
	if (!disk_valid_major(major)) {
		if (next_handler) {
			return next_handler(XHSTOP, major, minor, do_stop, key);
		} else {
			return EUNDEV;
		}
	}

	return xhdi_not_removable(major, minor, key);
}

static int32_t XHEject(uint16_t major, uint16_t minor, uint16_t do_eject, uint16_t key) {
	if (!disk_valid_major(major)) {
		if (next_handler) {
			return next_handler(XHEJECT, major, minor, do_eject, key);
		} else {
			return EUNDEV;
		}
	}

	return xhdi_not_removable(major, minor, key);
}

static int32_t XHInqDriver(uint16_t bios_device, char* name, char* version, char* company, uint16_t* ahdi_version, uint16_t* max_IPL) {
	if (!xhdi_valid_drive(bios_device)) {
		/* not our drive */
		if (next_handler) {
			return next_handler(XHINQDRIVER, bios_device, name, version, company, ahdi_version, max_IPL);
		} else {
			return EDRIVE;
		}
	}

	if (name)
		xhdi_strlcpy(name, DRIVER_NAME, DRIVER_NAME_MAXLENGTH);
	if (version)
		xhdi_strlcpy(version, DRIVER_VERSION, DRIVER_VERSION_MAXLENGTH);
	if (company)
		xhdi_strlcpy(company, DRIVER_COMPANY, DRIVER_COMPANY_MAXLENGTH);
	if (ahdi_version)
		*ahdi_version = ide_pun.version;
	if (max_IPL)
		*max_IPL = MAX_IPL;

	return E_OK;
}

static int32_t XHDriverSpecial(uint32_t key1, uint32_t key2, uint16_t subopcode, void* data) {
	if (next_handler) {
		return next_handler(XHDRIVERSPECIAL, key1, key2, subopcode, data);
	}

	return EINVFN; /* optional function, may return EINVFN */
}

static int32_t XHMediumChanged(uint16_t major, uint16_t minor) {
	if (!disk_valid_major(major) && next_handler) {
		return next_handler(XHMEDIUMCHANGED, major, minor);
	}

	return EINVFN; /* optional function, may return EINVFN */
}

static int32_t XHMiNTInfo(uint16_t opcode, void* data) {
	if (next_handler) {
		return next_handler(XHMINTINFO, opcode, data);
	}

	return EINVFN; /* optional function, may return EINVFN */
}

static int32_t xhdi_dos_limit(uint16_t which) {
	switch (which) {
		case XH_DL_SECSIZ:		return (int32_t)MAX_LOGSEC;
		case XH_DL_MINFAT:		return 1;
		case XH_DL_MAXFAT:		return 2;
		case XH_DL_MINSPC:		return 1;
		case XH_DL_MAXSPC:		return (int32_t)(MAX_CLUSTER / IDE_SECSIZE);
		case XH_DL_CLUSTS:		return (int32_t)MAX_FAT16_CL;
		case XH_DL_MAXSEC:		return (int32_t)XHDI_MAXSECS;
		case XH_DL_DRIVES:		return NUM_DRIVES;
		case XH_DL_CLSIZB:		return (int32_t)MAX_CLUSTER;
		case XH_DL_RDLEN:		return (int32_t)XHDI_MAXRDLEN;
		case XH_DL_CLUSTS12:	return MAX_FAT12_CL;
		case XH_DL_CLUSTS32:	return EINVFN;	/* No FAT32 support. */
		case XH_DL_BFLAGS:		return 1;		/* B_16 */
	}

	return EINVFN;
}

static int32_t XHDOSLimits(uint16_t which, uint32_t limit) {
	if (next_handler) {
		return next_handler(XHDOSLIMITS, which, limit);
	}

	/*
	 * Setting new limits is not supported. According to XHDI spec,
	 * XHDOSLimits should always return the current value and not an error.
	 */
	return xhdi_dos_limit(which);
}

static int32_t XHLastAccess(uint16_t major, uint16_t minor, uint32_t* ms) {
	if (!disk_valid_major(major)) {
		if (next_handler) {
			return next_handler(XHLASTACCESS, major, minor, ms);
		} else {
			return EUNDEV;
		}
	}

	if (minor != 0)
		return EUNDEV;

	if (ms)
		*ms = (ticks_get() - ide_access[major - IDE_MAJOR_FIRST]) * 5;

	return E_OK;
}

static int32_t XHReaccess(uint16_t major, uint16_t minor) {
	if (!disk_valid_major(major)) {
		if (next_handler) {
			return next_handler(XHREACCESS, major, minor);
		} else {
			return EUNDEV;
		}
	}

	if (minor != 0)
		return EUNDEV;

	return E_OK;
}

static int32_t XHInqTarget2(uint16_t major, uint16_t minor, uint32_t* blocksize,
							uint32_t* deviceflags, char* productname, uint16_t stringlen) {
	uint16_t unit;

	if (!disk_valid_major(major)) {
		if (next_handler) {
			return next_handler(XHINQTARGET2, major, minor, blocksize, deviceflags, productname, stringlen);
		} else {
			return EUNDEV;
		}
	}

	if (minor != 0)
		return EUNDEV;

	unit = major - IDE_MAJOR_FIRST;

	if (blocksize)
		*blocksize = IDE_SECSIZE;
	if (deviceflags)
		*deviceflags = xhdi_key[unit] ? XH_TARGET_RESERVED : 0;
	if (productname)
		xhdi_strlcpy(productname, ide_model[unit], stringlen);

	return E_OK;
}

static int32_t XHInqTarget(uint16_t major, uint16_t minor, uint32_t* blocksize,
						   uint32_t* deviceflags, char* productname) {
	if (!disk_valid_major(major)) {
		if (next_handler) {
			return next_handler(XHINQTARGET, major, minor, blocksize, deviceflags, productname);
		} else {
			return EUNDEV;
		}
	}

	return XHInqTarget2(major, minor, blocksize, deviceflags, productname, 33);
}

static int32_t XHGetCapacity(uint16_t major, uint16_t minor, uint32_t* blocks, uint32_t* blocksize) {
	if (!disk_valid_major(major)) {
		if (next_handler) {
			return next_handler(XHGETCAPACITY, major, minor, blocks, blocksize);
		} else {
			return EUNDEV;
		}
	}

	if (minor != 0)
		return EUNDEV;

	if (blocks)
		*blocks = ide_size[major - IDE_MAJOR_FIRST];
	if (blocksize)
		*blocksize = IDE_SECSIZE;

	return E_OK;
}

static int32_t XHReadWrite(uint16_t major, uint16_t minor, uint16_t rw, uint32_t sector,
						   uint16_t count, uint8_t* buf) {
	uint16_t unit;
	bool swap;
	int32_t ret;

	if (!disk_valid_major(major)) {
		if (next_handler) {
			return next_handler(XHREADWRITE, major, minor, rw, sector, count, buf);
		} else {
			return EUNDEV;
		}
	}

	if (minor != 0)
		return EUNDEV;

	unit = major - IDE_MAJOR_FIRST;
	if ((sector > ide_size[unit]) || (count > (ide_size[unit] - sector)))
		return ESECNF;

	/* EmuTOS extension: Rwabs without byteswap on IDE */
	swap = (rw & IDE_RW_NOSWAP) ? false : ide_swap[unit];

	ret = ide_rw(rw & IDE_RW_WRITE, sector, count, buf, unit, swap);
	if (!(rw & IDE_RW_WRITE))
		cache_flush();

	return ret;
}

/* The XHDI cookie points to ide_xhdi in idedrv.s.
 * It backs up all the registers according to the XHDI specification,
 * then calls the xhdi_handler() C implementation below.
 */
int32_t xhdi_handler(uint16_t* stack) {
	uint16_t opcode = *stack;

	switch (opcode)
	{
		case XHGETVERSION:
		{
			return XHGetVersion();
		}

		case XHINQTARGET:
		{
			struct XHINQTARGET_args
			{
				uint16_t opcode;
				uint16_t major;
				uint16_t minor;
				uint32_t* blocksize;
				uint32_t* deviceflags;
				char* productname;
			} *args = (struct XHINQTARGET_args *)stack;

			return XHInqTarget(args->major, args->minor, args->blocksize, args->deviceflags, args->productname);
		}

		case XHRESERVE:
		{
			struct XHRESERVE_args
			{
				uint16_t opcode;
				uint16_t major;
				uint16_t minor;
				uint16_t do_reserve;
				uint16_t key;
			} *args = (struct XHRESERVE_args *)stack;

			return XHReserve(args->major, args->minor, args->do_reserve, args->key);
		}

		case XHLOCK:
		{
			struct XHLOCK_args
			{
				uint16_t opcode;
				uint16_t major;
				uint16_t minor;
				uint16_t do_lock;
				uint16_t key;
			} *args = (struct XHLOCK_args *)stack;

			return XHLock(args->major, args->minor, args->do_lock, args->key);
		}

		case XHSTOP:
		{
			struct XHSTOP_args
			{
				uint16_t opcode;
				uint16_t major;
				uint16_t minor;
				uint16_t do_stop;
				uint16_t key;
			} *args = (struct XHSTOP_args *)stack;

			return XHStop(args->major, args->minor, args->do_stop, args->key);
		}

		case XHEJECT:
		{
			struct XHEJECT_args
			{
				uint16_t opcode;
				uint16_t major;
				uint16_t minor;
				uint16_t do_eject;
				uint16_t key;
			} *args = (struct XHEJECT_args *)stack;

			return XHEject(args->major, args->minor, args->do_eject, args->key);
		}

		case XHDRVMAP:
		{
			return XHDrvMap();
		}

		case XHINQDEV:
		{
			struct XHINQDEV_args
			{
				uint16_t opcode;
				uint16_t drv;
				uint16_t* major;
				uint16_t* minor;
				uint32_t* start;
				ide_bpb_t* bpb;
			} *args = (struct XHINQDEV_args *)stack;

			return XHInqDev(args->drv, args->major, args->minor, args->start, args->bpb);
		}

		case XHINQDRIVER:
		{
			struct XHINQDRIVER_args
			{
				uint16_t opcode;
				uint16_t bios_device;
				char* name;
				char* version;
				char* company;
				uint16_t* ahdi_version;
				uint16_t* maxIPL;
			} *args = (struct XHINQDRIVER_args *)stack;

			return XHInqDriver(args->bios_device, args->name, args->version, args->company, args->ahdi_version, args->maxIPL);
		}

		case XHNEWCOOKIE:
		{
			struct XHNEWCOOKIE_args
			{
				uint16_t opcode;
				uint32_t newcookie;
			} *args = (struct XHNEWCOOKIE_args *)stack;

			return XHNewCookie(args->newcookie);
		}

		case XHREADWRITE:
		{
			struct XHREADWRITE_args
			{
				uint16_t opcode;
				uint16_t major;
				uint16_t minor;
				uint16_t rw;
				uint32_t sector;
				uint16_t count;
				uint8_t* buf;
			} *args = (struct XHREADWRITE_args *)stack;

			return XHReadWrite(args->major, args->minor, args->rw, args->sector, args->count, args->buf);
		}

		case XHINQTARGET2:
		{
			struct XHINQTARGET2_args
			{
				uint16_t opcode;
				uint16_t major;
				uint16_t minor;
				uint32_t* blocksize;
				uint32_t* deviceflags;
				char* productname;
				uint16_t stringlen;
			} *args = (struct XHINQTARGET2_args *)stack;

			return XHInqTarget2(args->major, args->minor, args->blocksize, args->deviceflags, args->productname, args->stringlen);
		}

		case XHINQDEV2:
		{
			struct XHINQDEV2_args
			{
				uint16_t opcode;
				uint16_t drv;
				uint16_t* major;
				uint16_t* minor;
				uint32_t* start;
				ide_bpb_t* bpb;
				uint32_t* blocks;
				char* partid;
			} *args = (struct XHINQDEV2_args *)stack;

			return XHInqDev2(args->drv, args->major, args->minor, args->start, args->bpb, args->blocks, args->partid);
		}

		case XHDRIVERSPECIAL:
		{
			struct XHDRIVERSPECIAL_args
			{
				uint16_t opcode;
				uint32_t key1;
				uint32_t key2;
				uint16_t subopcode;
				void* data;
			} *args = (struct XHDRIVERSPECIAL_args *)stack;

			return XHDriverSpecial(args->key1, args->key2, args->subopcode, args->data);
		}

		case XHGETCAPACITY:
		{
			struct XHGETCAPACITY_args
			{
				uint16_t opcode;
				uint16_t major;
				uint16_t minor;
				uint32_t* blocks;
				uint32_t* blocksize;
			} *args = (struct XHGETCAPACITY_args *)stack;

			return XHGetCapacity(args->major, args->minor, args->blocks, args->blocksize);
		}

		case XHMEDIUMCHANGED:
		{
			struct XHMEDIUMCHANGED_args
			{
				uint16_t opcode;
				uint16_t major;
				uint16_t minor;
			} *args = (struct XHMEDIUMCHANGED_args *)stack;

			return XHMediumChanged(args->major, args->minor);
		}

		case XHMINTINFO:
		{
			struct XHMINTINFO_args
			{
				uint16_t opcode;
				uint16_t subopcode;
				void* data;
			} *args = (struct XHMINTINFO_args *)stack;

			return XHMiNTInfo(args->subopcode, args->data);
		}

		case XHDOSLIMITS:
		{
			struct XHDOSLIMITS_args
			{
				uint16_t opcode;
				uint16_t which;
				uint32_t limit;
			} *args = (struct XHDOSLIMITS_args *)stack;

			return XHDOSLimits(args->which, args->limit);
		}

		case XHLASTACCESS:
		{
			struct XHLASTACCESS_args
			{
				uint16_t opcode;
				uint16_t major;
				uint16_t minor;
				uint32_t* ms;
			} *args = (struct XHLASTACCESS_args *)stack;

			return XHLastAccess(args->major, args->minor, args->ms);
		}

		case XHREACCESS:
		{
			struct XHREACCESS_args
			{
				uint16_t opcode;
				uint16_t major;
				uint16_t minor;
			} *args = (struct XHREACCESS_args *)stack;

			return XHReaccess(args->major, args->minor);
		}

		default:
		{
			return EINVFN;
		}
	}
}

static void xhdi_uninstall(void) {
	Removecookie(C_XHDI);
	next_handler = NULL;
}

static void xhdi_install(void) {
	next_handler = NULL;
	Setcookie(C_XHDI, (uint32_t)ide_xhdi);
}

/* hddriver limit partitions by tos version, our tos4 is different though */
void IdeSetDosLimits(void) {
	static const uint16_t which[] = { XH_DL_SECSIZ, XH_DL_MAXSPC, XH_DL_CLUSTS, XH_DL_MAXSEC, XH_DL_CLSIZB, XH_DL_RDLEN };
	XHDI_HANDLER xhdi;
	long cookie;
	uint16_t i;

	/* not for magic */
	if (Getcookie(C_MagX, &cookie) == C_FOUND) 
		return;

	/* not for emutos */
	if (*((uint32_t*)(*((uint32_t*)0x4f2) + 0x2c)) == 0x45544F53UL)
		return;

	/* requires xhdi */
	if (Getcookie(C_XHDI, &cookie) != C_FOUND)
		return;

	xhdi = (XHDI_HANDLER)cookie;
	if ((((uint32_t*)cookie)[-1] != 0x27011992UL) || ((uint16_t)xhdi(XHGETVERSION) < 0x120))
		return;

	/* raise only, never lower what the os or driver already allows */
	for (i = 0; i < sizeof(which) / sizeof(which[0]); i++) {
		int32_t ours = xhdi_dos_limit(which[i]);
		int32_t cur = xhdi(XHDOSLIMITS, which[i], 0UL);
		if ((cur >= 0) && (cur < ours))
			xhdi(XHDOSLIMITS, which[i], (uint32_t)ours);
	}
}

#else

void IdeRaiseDosLimits(void) {
}

int32_t xhdi_handler(uint16_t* stack) {
	(void)stack;
	return EINVFN;
}

static void xhdi_install(void) {
}

static void xhdi_uninstall(void) {
}

#endif

/*-------------------------------------------------------------------------------
 *
 *	SCSI
 *
 *-----------------------------------------------------------------------------*/

#if ENABLE_SCSIDRV

#define SCSIDRIV_VERSION		0x0101
#define NUM_SCSIDRIV_HANDLES 	32

/* scsidriv return codes */
#define SELECT_ERROR			-1L
#define STATUS_ERROR			-2L
#define TIMEOUT_ERROR			-8L
#define DATATOOLONG_ERROR		-9L
#define PENDING_ERROR			-12L

#define IDE_BUS					2
#define MAX_BUS					IDE_BUS
#define DEVICES_PER_BUS			IDE_NUM_UNITS

#define MAXLEN_IDE				(255 * (uint32_t)IDE_SECSIZE)

/* scsi commands, from emutos scsicmds.h */
#define TEST_UNIT_READY		0x00
#define REQUEST_SENSE		0x03
#define READ6				0x08
#define WRITE6				0x0a
#define INQUIRY				0x12
#define READ_CAPACITY		0x25
#define READ10				0x28
#define WRITE10				0x2a

#define INQUIRY_LENGTH		36
#define REQSENSE_LENGTH		18
#define MAX_SCSI_CDBLEN		16


#define CHECK_DEVICE		1		/* for ide_ioctl() */

#define MAKE_UWORD(hi,lo)	(((uint16_t)(uint8_t)(hi) << 8) | (uint8_t)(lo))

typedef struct {
	uint8_t *cdbptr;
	int16_t cdblen;
	uint8_t *bufptr;
	int32_t buflen;
	int32_t timeout;
	uint16_t flags;
} IDECmd;

static struct {
	uint8_t error_code;
	uint8_t segment;
	uint8_t sense_key;
	uint8_t information[4];
	uint8_t addl_length;
	uint32_t cmd_specific;
	uint8_t asc;
	uint8_t ascq;
	uint8_t fru_code;
	uint8_t sense_specific[3];
} reqsense;

static struct {				/* space to build return data for Inquiry */
	uint8_t devtype;
	uint8_t devtype_mod;
	uint8_t versions;
	uint8_t response_fmt;
	uint8_t addl_length;
	uint8_t resvd;
	uint8_t flags1;
	uint8_t flags2;
	uint8_t vendor_id[8];
	uint8_t product_id[16];
	uint8_t product_rev[4];
} inquiry;

static int32_t ata_request_sense(int16_t dev,int16_t buflen,uint8_t *buffer);

static int32_t ide_ioctl(int16_t dev,uint16_t ctrl) {
	int32_t ret = EINVFN;

	switch(ctrl) {
	case CHECK_DEVICE:
		switch(ide_device_type(dev)) {
		case DEVTYPE_ATA:
			ret = ata_identify(dev);
			break;
		case DEVTYPE_ATAPI:
			ret = atapi_identify(dev);
			break;
		default:
			ret = EUNDEV;
			break;
		}
		break;
	}

	return ret;
}

/*
 * in the cdb, check the LUN and the bytes that should be zeroes
 *
 * the LUN should always be zero; the bytes that should be zero are
 * indicated by 1 bits in the 'zerobits' bitmask.  for example, if
 * zerobits contains 0x0872, bytes 1, 4-6, and 11 should be zero.
 *
 * note that INVALID_CDB takes precedence over INVALID_LUN, since an
 * invalid CDB should always cause a check condition, whereas an invalid
 * LUN may not.
 */
static int32_t check_lun_and_zeroes(IDECmd *cmd,uint16_t zerobits) {
	uint8_t *p;
	uint16_t mask;
	int32_t ret = E_OK;
	int i;

	for (i = 0, mask = 0x01, p = cmd->cdbptr; i < cmd->cdblen; i++, mask <<= 1, p++) {
		if ((zerobits & mask) && *p) {	/* should be zero but isn't */
			if ((i == 1)				/* handle byte containing LUN: */
			 && ((*p & 0x1f) == 0)) {	/*  if rest of byte is zero,   */
										/*  LUN must be non-zero       */
				ret = INVALID_LUN;		/* remember! */
				continue;
			}
			return INVALID_CDB;
		}
	}

	/*
	 * in the case where the non-LUN bits of CDB byte 1 are not expected
	 * to be zero (e,g, the READ6 command), byte 1 won't have been checked
	 * above, so check it now
	 */
	if (cmd->cdbptr[1] & 0xe0)
		ret = INVALID_LUN;

	return ret;
}

static uint32_t get_disk_size(int16_t dev) {
	return ide_size[dev];
}

/*
 * emulate a basic set of SCSI commands on an ATA device
 */
static int32_t handle_ata_device(int16_t dev,IDECmd *cmd) {
	uint16_t ifnum, ifdev, count;
	uint32_t start;
	int32_t info[2];
	int32_t ret, oldret;

	ifnum = dev / 2;
	ifdev = dev & 1;

	switch(cmd->cdbptr[0]) {
	case TEST_UNIT_READY:
		ret = check_lun_and_zeroes(cmd, 0x003e);
		/* at this time we do nothing except validate the CDB */
		break;
	case REQUEST_SENSE:
		ret = check_lun_and_zeroes(cmd, 0x002e);
		if (ret == INVALID_CDB)
			break;
		/*
		 * for invalid LUN, update stored sense, so that ata_request_sense()
		 * will fill in ASC & ASCQ (this is apparently standard SCSI)
		 */
		if (ret == INVALID_LUN)
			ifinfo[ifnum].dev[ifdev].sense = (uint8_t)ret;
		oldret = ret;
		ret = ata_request_sense(dev, (int16_t)cmd->buflen, cmd->bufptr);
		if (oldret == INVALID_LUN)	/* for invalid LUN, we clear the error code, */
			cmd->bufptr[0] = 0x00;	/* which is also apparently standard SCSI    */
		break;
	case INQUIRY:
		ret = check_lun_and_zeroes(cmd, 0x002e);
		if (ret == INVALID_CDB)
			break;
		/* direct access device unless LUN is invalid ... */
		inquiry.devtype = (ret==INVALID_LUN) ? 0x7f : 0x00;
		ret = ata_identify(dev);	/* reads into identify structure */
		if (ret)
			break;
		/*
		 * initialise Inquiry data, then copy to user's buffer
		 */
		inquiry.devtype_mod = 0;
		inquiry.versions = 0x02;		/* iso=0, ecma=0, ansi=2 */
		inquiry.response_fmt = 0x02;	/* scsi 2 */
		inquiry.addl_length = INQUIRY_LENGTH - 1;
		inquiry.resvd = 0;
		inquiry.flags1 = 0;
		inquiry.flags2 = 0;
		memcpy(inquiry.vendor_id, identify.model_number, 24);
		memcpy(inquiry.product_rev, identify.firmware_revision, 4);
		memcpy(cmd->bufptr, &inquiry, (cmd->buflen < INQUIRY_LENGTH) ? (size_t)cmd->buflen : INQUIRY_LENGTH);
		break;
	case READ_CAPACITY:
		ret = check_lun_and_zeroes(cmd, 0x07fe);
		if (ret)
			break;
		ret = ata_identify(dev);
		if (ret)
			break;
		/* lba28 only */
		info[0] = (((uint32_t)identify.numsecs_lba28[1] << 16) | identify.numsecs_lba28[0]) - 1;
		info[1] = IDE_SECSIZE;
		memcpy(cmd->bufptr, (void *)info, 2*sizeof(int32_t));
		break;
	case READ6:
		ret = check_lun_and_zeroes(cmd, 0x0020);
		if (ret)
			break;
		start = ((uint32_t)cmd->cdbptr[1] << 16) + MAKE_UWORD(cmd->cdbptr[2], cmd->cdbptr[3]);
		count = cmd->cdbptr[4];
		if (!count)
			count = 256;
		if (start + count > get_disk_size(dev)) {
			ret = INVALID_SECTOR;
			break;
		}
		ret = ide_rw(IDE_RW_READ, start, count, cmd->bufptr, dev, ide_swap[dev]);
		break;
	case READ10:
		ret = check_lun_and_zeroes(cmd, 0x0242);
		if (ret)
			break;
		start = MAKE_UWORD(cmd->cdbptr[2], cmd->cdbptr[3]);
		start = (start << 16) + MAKE_UWORD(cmd->cdbptr[4], cmd->cdbptr[5]);
		count = MAKE_UWORD(cmd->cdbptr[7], cmd->cdbptr[8]);
		if (start + count > get_disk_size(dev)) {
			ret = INVALID_SECTOR;
			break;
		}
		if (count)
			ret = ide_rw(IDE_RW_READ, start, count, cmd->bufptr, dev, ide_swap[dev]);
		break;
	case WRITE6:
		ret = check_lun_and_zeroes(cmd, 0x0020);
		if (ret)
			break;
		start = ((uint32_t)cmd->cdbptr[1] << 16) + MAKE_UWORD(cmd->cdbptr[2], cmd->cdbptr[3]);
		count = cmd->cdbptr[4];
		if (!count)
			count = 256;
		if (start + count > get_disk_size(dev)) {
			ret = INVALID_SECTOR;
			break;
		}
		ret = ide_rw(IDE_RW_WRITE, start, count, cmd->bufptr, dev, ide_swap[dev]);
		break;
	case WRITE10:
		ret = check_lun_and_zeroes(cmd, 0x0242);
		if (ret)
			break;
		start = MAKE_UWORD(cmd->cdbptr[2], cmd->cdbptr[3]);
		start = (start << 16) + MAKE_UWORD(cmd->cdbptr[4], cmd->cdbptr[5]);
		count = MAKE_UWORD(cmd->cdbptr[7], cmd->cdbptr[8]);
		if (start + count > get_disk_size(dev)) {
			ret = INVALID_SECTOR;
			break;
		}
		if (count)
			ret = ide_rw(IDE_RW_WRITE, start, count, cmd->bufptr, dev, ide_swap[dev]);
		break;
	default:
		/* check condition: invalid opcode */
		ret = INVALID_OPCODE;
		break;
	}

	if (ret <= 0)
		return ret;

	/*
	 * a check condition was detected, save the details for later
	 */
	ifinfo[ifnum].dev[ifdev].sense = (uint8_t)ret;

	return 0x02;	/* check condition */
}

/*
 * set device / command / bytecount for ATAPI device in IDE registers
 */
static void atapi_rw_start(volatile struct IDE *interface,uint16_t ifdev,uint16_t bytecount,uint8_t cmd) {
	set_cylinder(interface,bytecount);
	set_command_head(interface,cmd,0xa0|IDE_DEVICE(ifdev));
}

/*
 * send CDB to ATAPI device
 */
static void atapi_send_cdb(int16_t dev,uint8_t *cdbptr,int16_t cdblen) {
	struct IFINFO *info;
	volatile struct IDE *interface;
	uint16_t cdb[MAX_SCSI_CDBLEN/sizeof(uint16_t)];
	int16_t ifnum, ifdev, packetlen;

	ifnum = dev / 2;
	ifdev = dev & 1;

	info = &ifinfo[ifnum];
	interface = info->base_address;
	packetlen = info->dev[ifdev].packet_size;

	/* copy cdb to word-aligned area with zero fill */
	memset(cdb,0,MAX_SCSI_CDBLEN);
	memcpy(cdb,(void *)cdbptr,(cdblen < packetlen) ? cdblen : packetlen);

	/*
	 * we assume that data on ATAPI devices is always byte-swapped,
	 * so iff we have a twisted cable, we don't byte-swap
	 */
	if (info->twisted_cable) {
		ide_put_data((volatile struct IDE *)(((uint32_t)interface)+1),(uint8_t *)cdb,packetlen,false);
	} else {
		ide_put_data(interface,(uint8_t *)cdb,packetlen,true);
	}
}

/*
 * send SCSI commands to an ATAPI device
 */
static int32_t handle_atapi_device(int16_t dev,IDECmd *cmd) {
	struct IFINFO *info;
	volatile struct IDE *interface;
	uint8_t *buf;
	uint16_t bytecount, ifdev, ifnum;
	uint8_t status;

	ifnum = dev / 2;
	ifdev = dev & 1;
	info = ifinfo + ifnum;
	interface = info->base_address;

	if (ide_select_device(interface,ifdev) < 0)
		return SELECT_ERROR;

	/* determine byte count for cdb packet */
	bytecount = (cmd->buflen < ATAPI_MAX_BYTECOUNT) ? (uint16_t)cmd->buflen : ATAPI_MAX_BYTECOUNT;

	atapi_rw_start(interface,ifdev,bytecount,IDE_CMD_ATAPI_PACKET);
	if (wait_for_not_BSY(interface,SHORT_TIMEOUT))
		return TIMEOUT_ERROR;

	/* send the packet containing the cdb */
	atapi_send_cdb(dev,cmd->cdbptr,cmd->cdblen);

	buf = cmd->bufptr;
	while(1) {
		if (wait_for_not_BSY(interface,cmd->timeout))
			return TIMEOUT_ERROR;

		status = IDE_READ_STATUS(interface);	/* status, clear pending interrupt */
		if (!(status & IDE_STATUS_DRQ))
			break;

		/*
		 * find out how many bytes the device wants to send (or receive),
		 * and get (or put) them.
		 */
		bytecount = IDE_READ_CYLINDER_HIGH_CYLINDER_LOW(interface);
		if (cmd->flags == IDE_RW_WRITE) {
			if (info->twisted_cable) {
				ide_put_data((volatile struct IDE *)(((uint32_t)interface)+1),buf,bytecount,false);
			} else {
				ide_put_data(interface,buf,bytecount,true);
			}
		} else {
			if (info->twisted_cable) {
				ide_get_data((volatile struct IDE *)(((uint32_t)interface)+1),buf,bytecount,false);
			} else {
				ide_get_data(interface,buf,bytecount,true);
			}
		}
		buf += bytecount;
	}

	if (status & IDE_STATUS_DF)
		return STATUS_ERROR;

	if (status & IDE_STATUS_ERR) {
		status = IDE_READ_ERROR(interface);
		if (status&0xf0) {		/* non-zero sense key */
			return 0x02;		/* check condition */
		}
	}

	return E_OK;
}

static int32_t send_ide_command(int16_t dev,IDECmd *cmd) {
	int32_t ret;

	switch(ide_device_type(dev)) {
	case DEVTYPE_ATA:
		ret = handle_ata_device(dev, cmd);
		break;
	case DEVTYPE_ATAPI:
		ret = handle_atapi_device(dev, cmd);
		break;
	default:
		ret = STATUS_ERROR;		/* "can't happen" */
	}

	return ret;
}

/*
 * creates a request sense response based on the last 'check condition'
 */
static int32_t ata_request_sense(int16_t dev,int16_t buflen,uint8_t *buffer) {
	uint16_t ifnum, ifdev;
	uint8_t sense, *senseptr;

	memset(&reqsense, 0, REQSENSE_LENGTH);
	reqsense.addl_length = (REQSENSE_LENGTH-1) - 7;

	ifnum = dev / 2;
	ifdev = dev & 1;

	senseptr = &ifinfo[ifnum].dev[ifdev].sense;
	sense = *senseptr;		/* get last saved check condition */
	*senseptr = 0;			/*  & reset it                    */

	if (sense) {
		reqsense.error_code = 0xf0;	/* valid / error code 0x70 */
		reqsense.sense_key = 0x05;	/* illegal request */
	}

	switch(sense) {
	case INVALID_OPCODE:
		reqsense.asc = 0x20;		/* invalid command operation code */
		break;
	case INVALID_SECTOR:
		reqsense.asc = 0x21;		/* logical block address out of range */
		break;
	case INVALID_CDB:
		reqsense.asc = 0x24;		/* invalid field in cdb */
		break;
	case INVALID_LUN:
		reqsense.asc = 0x25;		/* logical unit not supported */
		break;
	}

	memcpy(buffer, &reqsense, (buflen < REQSENSE_LENGTH) ? buflen : REQSENSE_LENGTH);

	return E_OK;
}

/*
 * issue REQUEST SENSE on ATAPI
 */
static int32_t atapi_request_sense(int16_t dev,int16_t buflen,uint8_t *buffer) {
	uint8_t cdb[6];
	IDECmd cmd;

	cdb[0] = REQUEST_SENSE;
	cdb[1] = 0;
	cdb[2] = 0;
	cdb[3] = 0;
	cdb[4] = REQSENSE_LENGTH;
	cdb[5] = 0;

	cmd.cdbptr = cdb;
	cmd.cdblen = 6;
	cmd.bufptr = buffer;
	cmd.buflen = buflen;
	cmd.timeout = XFER_TIMEOUT;
	cmd.flags = IDE_RW_READ;

	return handle_atapi_device(dev, &cmd);
}

static int32_t ide_request_sense(int16_t dev,int16_t buflen,uint8_t *buffer) {
	int32_t ret;

	switch(ide_device_type(dev)) {
	case DEVTYPE_ATA:
		ret = ata_request_sense(dev, buflen, buffer);
		break;
	case DEVTYPE_ATAPI:
		ret = atapi_request_sense(dev, buflen, buffer);
		break;
	default:
		ret = STATUS_ERROR;		/* "can't happen" */
	}

	return ret;
}

typedef struct {
	uint32_t hi;
	uint32_t lo;
} DLONG;

typedef uint16_t *SCSIHandle;

typedef struct {
	SCSIHandle handle;
	uint8_t *cdb;				/* pointer to CDB */
	uint16_t cdblen;			/* CDB length */
	void *buffer;				/* data buffer */
	uint32_t xferlen;			/* transfer length */
	uint8_t *sensebuf;			/* buffer for Request Sense (18 Bytes) */
	uint32_t timeout;			/* in ticks (5msec units) */
	uint16_t flags;				/* ignored by us */
} SCSICmd;

typedef struct {
	uint32_t busavail;
	uint8_t reserved[28];
} SCSIPrivate;

typedef struct {
	SCSIPrivate private;		/* for driver use only, subject to change */
	char busname[20];			/* e.g. 'SCSI', 'ACSI', 'IDE' */
	uint16_t busnum;
	uint16_t features;
		#define cArbit		0x01	/* bus supports arbitration */
		#define cAllCmds	0x02	/* can use all SCSI commands */
		#define cTargCtrl	0x04	/* target-controlled (standard for SCSI) */
									/* other features are never set by us */
	uint32_t maxlen;			/* maximum transfer length on this bus */
} BusInfo;

typedef struct {
	uint8_t private[32];		/* driver use only */
	DLONG SCSIId;
} DevInfo;

typedef int32_t cdecl (*SCSITargetFunc)(int16_t bus, ...);

typedef struct {
	uint16_t version;			/* in BCD: 0x0100 = 1.00 */

	int32_t cdecl (*In)(SCSICmd *cmd);
	int32_t cdecl (*Out)(SCSICmd *cmd);
	int32_t cdecl (*InquireSCSI)(int16_t what, BusInfo *info);
		#define cInqFirst	0	/* values for 'what' (both InquireSCSI() & InquireBus() */
		#define cInqNext	1
	int32_t cdecl (*InquireBus)(int16_t what, int16_t busnum, DevInfo *info);
	int32_t cdecl (*CheckDev)(int16_t busnum, const DLONG *SCSIId, char *name, uint16_t *features);
	int32_t cdecl (*RescanBus)(int16_t busnum);
	int32_t cdecl (*Open)(int16_t busnum, const DLONG *SCSIId, uint32_t *MaxLen);
	int32_t cdecl (*Close)(SCSIHandle handle);
	int32_t cdecl (*Error)(SCSIHandle handle, int16_t rwflag, int16_t errnum);
		#define cErrRead	0	/* values for 'rwflag' */
		#define cErrWrite	1
		#define cErrMediach	0	/* bit numbers for 'errnum' */
		#define cErrReset	1

	/* target mode, not supported */
	SCSITargetFunc Install;
	SCSITargetFunc Deinstall;
	SCSITargetFunc GetCmd;
	SCSITargetFunc SendData;
	SCSITargetFunc GetData;
	SCSITargetFunc SendStatus;
	SCSITargetFunc SendMsg;
	SCSITargetFunc GetMsg;
	uint8_t *ReqData;
} SCSIRoot;

typedef struct {
	uint16_t features;	/* typically the same as the bus features */
	uint8_t status;		/* handle status */
#define IN_USE		0x01
	uint8_t busdev;		/* bits 7-4: bus#, bits 3-0: dev# */
	uint16_t errors;	/* only bits 0 & 1 are defined (see scsidriv_Error()) */
} HandleEntry;

static int32_t cdecl scsidriv_In(SCSICmd *cmd);
static int32_t cdecl scsidriv_Out(SCSICmd *cmd);
static int32_t cdecl scsidriv_InquireSCSI(int16_t what, BusInfo *info);
static int32_t cdecl scsidriv_InquireBus(int16_t what, int16_t busnum, DevInfo *info);
static int32_t cdecl scsidriv_CheckDev(int16_t busnum, const DLONG *SCSIId, char *name, uint16_t *features);
static int32_t cdecl scsidriv_RescanBus(int16_t busnum);
static int32_t cdecl scsidriv_Open(int16_t busnum, const DLONG *SCSIId, uint32_t *MaxLen);
static int32_t cdecl scsidriv_Close(SCSIHandle handle);
static int32_t cdecl scsidriv_Error(SCSIHandle handle, int16_t rwflag, int16_t errnum);
static int32_t cdecl scsidriv_NoTarget(int16_t bus, ...);

/*
 * the structure pointed to by the 'SCSI' cookie must be in RAM,
 * since adding subsequent SCSI driver handlers is done by overwriting
 * the existing data, not reallocating the cookie.
 */
static SCSIRoot scsidriv_root;

static const SCSIRoot scsidriv_root_init =
{
	SCSIDRIV_VERSION,
	scsidriv_In,
	scsidriv_Out,
	scsidriv_InquireSCSI,
	scsidriv_InquireBus,
	scsidriv_CheckDev,
	scsidriv_RescanBus,
	scsidriv_Open,
	scsidriv_Close,
	scsidriv_Error,
	scsidriv_NoTarget,
	scsidriv_NoTarget,
	scsidriv_NoTarget,
	scsidriv_NoTarget,
	scsidriv_NoTarget,
	scsidriv_NoTarget,
	scsidriv_NoTarget,
	scsidriv_NoTarget,
	NULL
};

static bool scsidriv_installed;

static uint32_t detected_busses;

/*
 * bitmap of detected devices on each bus
 */
static uint16_t detected_devices[MAX_BUS+1];

/*
 * handle area
 */
static HandleEntry handle_array[NUM_SCSIDRIV_HANDLES];

/*
 * scsidriv_init(): initialise SCSI driver processing
 *
 * . initialise the data area pointed to by the 'SCSI' cookie
 * - scan all detected busses for all devices & update detected_devices[] array
 * - initialise handles
 */
static void scsidriv_init(void) {
	int bus, i;
	HandleEntry *h;
	uint32_t bit;

	scsidriv_root = scsidriv_root_init;

	detected_busses = has_ide ? (1UL << IDE_BUS) : 0UL;

	for (bus = 0, bit = 1; bus <= MAX_BUS; bus++, bit <<= 1)
		if (detected_busses & bit)
			scsidriv_RescanBus(bus);

	for (i = 0, h = handle_array; i < NUM_SCSIDRIV_HANDLES; i++, h++)
		h->status = 0;
}

/*
 * check for valid bus
 */
static bool valid_bus(int16_t busnum) {
	if ((busnum < 0) || (busnum > MAX_BUS))
		return false;

	if (!(detected_busses & (1UL<<busnum)))
		return false;

	return true;
}

/*
 * check for valid bus & valid device
 */
static bool valid_bus_and_device(int16_t busnum, uint32_t devnum) {
	if (!valid_bus(busnum))
		return false;

	if (devnum >= DEVICES_PER_BUS)
		return false;

	if (!(detected_devices[busnum] & (1<<(int16_t)devnum)))
		return false;

	return true;
}

/*
 * return maxlen for specified bus
 *
 * returns 0 if unknown bus
 */
static uint32_t get_bus_maxlen(int16_t busnum) {
	uint32_t maxlen = 0UL;

	switch(busnum)
	{
	case IDE_BUS:
		maxlen = MAXLEN_IDE;
		break;
	}

	return maxlen;
}

/*
 * get name, features, and maxlen for specified bus
 *
 * returns EUNDEV for an invalid bus number
 */
static int32_t get_bus_info(int16_t busnum, char *name, uint16_t *features, uint32_t *maxlen) {
	if (!valid_bus(busnum))
		return EUNDEV;

	switch(busnum)
	{
	case IDE_BUS:
		strcpy(name, "Atari IDE");
		*features = cAllCmds;
		break;
	default:		/* shouldn't happen */
		return EUNDEV;
	}

	*maxlen = get_bus_maxlen(busnum);

	return 0;
}

/*
 * get ptr to handle entry for specified handle
 *
 * returns NULL if handle is invalid
 */
static HandleEntry *get_handle_entry(SCSIHandle handle) {
	int i;
	HandleEntry *h;

	for (i = 0, h = handle_array; i < NUM_SCSIDRIV_HANDLES; i++, h++)
		if (handle == &h->features)
			return h;

	return NULL;
}

/*
 * common routine used by scsidriv_In() & scsidriv_Out()
 *
 * 'write' parameter: 0 => read, else write
 */
static int32_t scsidriv_InOut(int16_t write, SCSICmd *cmd) {
	HandleEntry *h;
	int32_t rc, rc2;
	int bus, dev;

	/* check for valid handle */
	h = get_handle_entry(cmd->handle);
	if (!h)
		return EIHNDL;

	/* check for pending error */
	if (h->errors)
		return PENDING_ERROR;

	bus = h->busdev >> 4;
	dev = h->busdev & 0x0f;

	if (cmd->xferlen > get_bus_maxlen(bus))
		return DATATOOLONG_ERROR;

	rc = EIHNDL;

	switch(bus)
	{
	case IDE_BUS:
		{
			IDECmd ide;

			ide.cdbptr = cmd->cdb;
			ide.cdblen = cmd->cdblen;
			ide.bufptr = cmd->buffer;
			ide.buflen = cmd->xferlen;
			ide.timeout = cmd->timeout;
			ide.flags = write ? IDE_RW_WRITE : IDE_RW_READ;
			rc = send_ide_command(dev, &ide);
			if (!write)
				cache_flush();
			if (rc < 0L)		/* -ve: already have the correct return code */
				break;

			/*
			 * if check condition AND request sense buffer is supplied, fill it in
			 */
			rc &= 0x00ff;		/* isolate status byte */
			if ((rc & 0x02) && cmd->sensebuf)
			{
				rc2 = ide_request_sense(dev, REQSENSE_LENGTH, cmd->sensebuf);
				if (rc2 < 0)	/* an error doing request sense is bad ... */
					rc = rc2;
			}
		}
		break;
	default:
		break;
	}

	return rc;
}

/*
 * scsidriv_In(): issue input command
 */
static int32_t cdecl scsidriv_In(SCSICmd *cmd) {
	return scsidriv_InOut(0, cmd);
}

/*
 * scsidriv_Out(): issue output command
 */
static int32_t cdecl scsidriv_Out(SCSICmd *cmd) {
	return scsidriv_InOut(1, cmd);
}

/*
 * scsidriv_InquireSCSI(): determine available busses
 */
static int32_t cdecl scsidriv_InquireSCSI(int16_t what, BusInfo *info) {
	int bus;
	uint32_t bit;

	if (what == cInqFirst)
		info->private.busavail = 0;

	/*  have we reported all busses we know? */
	if ((info->private.busavail & detected_busses) == detected_busses)
		return EUNDEV;					/* this is what HDDRIVER returns */

	for (bus = 0, bit = 1; bus <= MAX_BUS; bus++, bit <<= 1)
	{
		if ((detected_busses & bit) && !(info->private.busavail & bit))
		{
			info->private.busavail |= bit;	/* don't report again */
			break;
		}
	}

	info->busnum = bus;
	if (get_bus_info(bus, info->busname, &info->features, &info->maxlen) < 0)
		return EUNDEV;

	return 0L;
}

/*
 * scsidriv_InquireBus(): determine available devices on bus
 */
static int32_t cdecl scsidriv_InquireBus(int16_t what, int16_t busnum, DevInfo *info) {
	int dev;
	uint16_t bit;

	if (!valid_bus(busnum))
		return -1L;

	if (what == cInqFirst)
		info->private[0] = 0;				/* next device to check */

	for (dev = info->private[0], bit = (1<<dev); dev < DEVICES_PER_BUS; dev++, bit <<= 1)
	{
		if (detected_devices[busnum] & bit)
		{
			info->SCSIId.hi = 0UL;
			info->SCSIId.lo = dev;
			info->private[0] = dev + 1;		/* for next time */
			return 0L;
		}
	}

	info->private[0] = DEVICES_PER_BUS;		/* so next cInqNext will exit immediately */

	return -1L;		/* this is what HDDRIVER returns */
}

/*
 * scsidriv_CheckDev(): like scsidriv_InquireSCSI, except a specific bus/device
 *
 * note that the name returned is the name of the bus, not the device
 */
static int32_t cdecl scsidriv_CheckDev(int16_t busnum, const DLONG *SCSIId, char *name, uint16_t *features) {
	uint32_t dummy;

	if (!valid_bus_and_device(busnum,SCSIId->lo))
		return EUNDEV;

	if (get_bus_info(busnum, name, features, &dummy) < 0)
		return EUNDEV;

	return 0L;
}

/*
 * scsidriv_RescanBus(): rescan specified bus for devices
 */
static int32_t cdecl scsidriv_RescanBus(int16_t busnum) {
	int dev;
	uint16_t bit;
	int32_t ret;

	if (!valid_bus(busnum))
		return -1L;

	detected_devices[busnum] = 0;

	for (dev = 0, bit = 1; dev < DEVICES_PER_BUS; dev++, bit <<= 1)
	{
		switch(busnum)
		{
		case IDE_BUS:
			ret = ide_ioctl(dev, CHECK_DEVICE);
			break;
		default:
			ret = -1;
			break;
		}
		if (ret == 0)
			detected_devices[busnum] |= bit;
	}

	return 0L;
}

/*
 * scsidriv_Open(): get a handle for use with scsidriv_In()/scsidriv_Out()
 *
 * the handle returned is actually a pointer to a uint16_t containing the features supported
 */
static int32_t cdecl scsidriv_Open(int16_t busnum, const DLONG *SCSIId, uint32_t *MaxLen) {
	int i;
	HandleEntry *h;
	char dummy[20];

	if (!valid_bus_and_device(busnum,SCSIId->lo))
		return EUNDEV;

	/*
	 * look for unused handle
	 */
	for (i = 0, h = handle_array; i < NUM_SCSIDRIV_HANDLES; i++, h++)
		if (!(h->status & IN_USE))
			break;

	if (i >= NUM_SCSIDRIV_HANDLES)
		return ENHNDL;

	if (get_bus_info(busnum, dummy, &h->features, MaxLen) < 0)
		return EUNDEV;

	h->status = IN_USE;
	h->errors = 0;
	h->busdev = (uint8_t)(((busnum & 0x0f) << 4) | (SCSIId->lo & 0x0f));

	return (int32_t)&h->features;
}

/*
 * scsidriv_Close(): free up a handle
 */
static int32_t cdecl scsidriv_Close(SCSIHandle handle) {
	HandleEntry *h;

	h = get_handle_entry(handle);
	if (!h)
		return EIHNDL;
	if (!(h->status & IN_USE))
		return EIHNDL;

	h->status &= ~IN_USE;

	return 0L;
}

/*
 * scsidriv_Error(): read/write error status
 *
 * . read: get the error bitmap for the specified handle, then clear it
 * . write: set the specified error bit in all *other* open handles for
 *          the device associated with the specified handle
 */
static int32_t cdecl scsidriv_Error(SCSIHandle handle, int16_t rwflag, int16_t errnum) {
	HandleEntry *h, *p;
	int i;
	int32_t rc;

	h = get_handle_entry(handle);
	if (!h)
		return EIHNDL;
	if (!(h->status & IN_USE))
		return EIHNDL;

	switch(rwflag)
	{
	case cErrRead:		/* return error bitmap for this handle */
		rc = h->errors;		/* get bitmap */
		h->errors = 0;		/* & reset it */
		break;
	case cErrWrite:		/* set error bit in all other handles for this device */
		if ((errnum < cErrMediach) || (errnum > cErrReset))
			return -1L;
		for (i = 0, p = handle_array; i < NUM_SCSIDRIV_HANDLES; i++, p++)
			if ((p != h) && (p->status & IN_USE) && (p->busdev == h->busdev))
				p->errors |= (1 << errnum);
		rc = 0L;
		break;
	default:
		return -1L;
	}

	return rc;
}

static int32_t cdecl scsidriv_NoTarget(int16_t bus, ...) {
	(void)bus;
	return EINVFN;
}

static void scsidriv_install(void) {
	scsidriv_init();
	Setcookie(C_SCSI, (uint32_t)&scsidriv_root);
	scsidriv_installed = true;
}

static void scsidriv_uninstall(void) {
	if (!scsidriv_installed)
		return;

	Removecookie(C_SCSI);
	scsidriv_installed = false;
}

#elif ENABLE_IDE

static bool scsidriv_installed;

static void scsidriv_install(void) {
}

static void scsidriv_uninstall(void) {
}

#endif

/*-------------------------------------------------------------------------------
 *
 *	public
 *
 *-----------------------------------------------------------------------------*/

bool IdeInit(void) {
#if ENABLE_IDE
	if (!ide_inited) {
		ide_ready = ide_init();
		ide_inited = true;
	}
	return ide_ready;
#else
	return false;
#endif
}

bool IdeDriverPresent(void) {
	ide_pun_t* pun = *((ide_pun_t**)pun_ptr);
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
	for (i = 0; i < NUM_IDE_INTERFACES; i++) {
		if ((has_ide & (1 << i)) && ifinfo[i].twisted_cable)
			return true;
	}
#endif	
	return false;
}

#if ENABLE_IDE
static void ide_install(void) {
	ide_pun_t* pun = *((ide_pun_t**)pun_ptr);
	uint16_t maxsec;

	ide_scan();
	if (ide_drvmap == 0)
		return;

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
	*((ide_pun_t**)pun_ptr) = &ide_pun;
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
}

static void ide_uninstall(void) {
	_BCB** bufl = (_BCB**)_bufl;
	_BCB* b;
	uint16_t i;

	if (!ide_installed)
		return;

	xhdi_uninstall();

	/* magic: Dlock flushes through us and drops the drive, nothing can relog it before we are gone */
	for (i = 0; i < NUM_DRIVES; i++) {
		if ((ide_drvmap & (1UL << i)) && (gemdos(0x135, 1, i) == 0))
			gemdos(0x135, 0, i);
	}

	/* flush while our vectors are still in the hdv_rw chain */
	for (i = 0; i < 2; i++) {
		for (b = bufl[i]; b; b = b->b_link) {
			if ((b->b_bufdrv >= 0) && b->b_dirty && (Rwabs(1, b->b_bufr, 1, b->b_bufrec, b->b_bufdrv) == 0))
				b->b_dirty = 0;
		}
	}

	ide_remove_vectors();

	if (ide_bufl_old) {
		uint8_t** old = ide_bufl_old;
		uint16_t n = ide_bufl_count;
		for (i = 0; i < 2; i++) {
			for (b = bufl[i]; b && n; b = b->b_link, n--) {
				b->b_bufr = (char*)*old++;
				b->b_bufdrv = -1;
				b->b_dirty = 0;
			}
		}
		Mfree(ide_bufl_old);
		ide_bufl_old = NULL;
		ide_bufl_count = 0;
		ide_bufl_size = 0;
	} else {
		for (i = 0; i < 2; i++) {
			for (b = bufl[i]; b; b = b->b_link) {
				if ((b->b_bufdrv >= 0) && (b->b_bufdrv < NUM_DRIVES) && (ide_drvmap & (1UL << b->b_bufdrv)))
					b->b_bufdrv = -1;
			}
		}
	}
	ide_newbufl = false;

	*_drvbits &= ~ide_drvmap;
	*_bootdev = ide_oldbootdev;
	*((ide_pun_t**)pun_ptr) = ide_oldpun;
	ide_installed = false;

	/* tos: Causemc forgets the drive, the relog attempt fails without us so nothing stays cached */
	for (i = 0; i < NUM_DRIVES; i++) {
		if (ide_drvmap & (1UL << i))
			gemdos(0x50, i);
	}
}
#endif

bool IdeInstalled(void) {
#if ENABLE_IDE
	return (ide_installed || scsidriv_installed) ? true : false;
#else
	return false;
#endif	
}

bool InstallIde(void) {
#if ENABLE_IDE

	if (!ide_ready) {
		return false;
	}

	if (IdeInstalled()) {
		return true;
	}

	scsidriv_install();
	ide_install();
	return IdeInstalled();
#else
	return false;
#endif
}

void UninstallIde(void) {
#if ENABLE_IDE
	scsidriv_uninstall();
	ide_uninstall();
#endif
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

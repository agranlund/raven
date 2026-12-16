;-------------------------------------------------------------------------------
; Raven fallback IDE driver
; (c) 2026 Anders Granlund
;
; Heavily derived from EmuTOS ide.c, disk.c, blkdev.c
; Copyright (C) 2001-2025 The EmuTOS development team
; https://github.com/emutos/emutos
;
;-------------------------------------------------------------------------------
;
; This file is free software  you can redistribute it and/or modify
; it under the terms of the GNU General Public License as published by
; the Free Software Foundation  either version 2, or (at your option)
; any later version.
;
; This file is distributed in the hope that it will be useful,
; but WITHOUT ANY WARRANTY  without even the implied warranty of
; MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
; GNU General Public License for more details.
;
; You should have received a copy of the GNU General Public License
; along with this program  if not, write to the Free Software
; Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.
;
;-------------------------------------------------------------------------------

	.EXPORT ide_probe			; i16  ide_probe(void* addr)
	.EXPORT ide_delay400		; void ide_delay400(void* altstatus)
	.EXPORT ide_rdsec			; void ide_rdsec(void* data, void* buf)
	.EXPORT ide_rdsec_swap		; void ide_rdsec_swap(void* data, void* buf)
	.EXPORT ide_wrsec			; void ide_wrsec(void* data, void* buf)
	.EXPORT ide_wrsec_swap		; void ide_wrsec_swap(void* data, void* buf)
	.EXPORT ide_install_vectors	; void ide_vectors(void)
	.EXPORT ide_remove_vectors	; void ide_unvectors(void)
	.EXPORT ide_critic			; i32  ide_critic(i16 err, i16 dev)
	.EXPORT ide_xhdi			; xhdi cookie entry

	.EXPORT ide_dummy_ptermres_for_magic

	.XREF	ide_hdv_rw			; i32 ide_hdv_rw(ide_rwargs_t* args)
	.XREF	ide_hdv_bpb			; i32 ide_hdv_bpb(i16 dev)
	.XREF	ide_hdv_mediach		; i32 ide_hdv_mediach(i16 dev)
	.XREF	ide_drvmap			; u32 logical drives we own
	.XREF	ide_unitmap			; u8  physical units we own

	.XREF	xhdi_handler		; i32 xhdi_handler(u8* args)

	.TEXT

;----------------------------------------------------------
; void ide_install_vectors(void)
;----------------------------------------------------------
ide_install_vectors:
	move.w	sr,-(sp)
	or.w	#0x0700,sr
	move.l	0x476.w,old_rw
	move.l	#new_rw,0x476.w
	move.l	0x472.w,old_bpb
	move.l	#new_bpb,0x472.w
	move.l	0x47e.w,old_mediach
	move.l	#new_mediach,0x47e.w
	move.w	(sp)+,sr
	rts

;----------------------------------------------------------
; void ide_remove_vectors(void)
;----------------------------------------------------------
ide_remove_vectors:
	move.w	sr,-(sp)
	or.w	#0x0700,sr
	move.l	old_rw,0x476.w
	move.l	old_bpb,0x472.w
	move.l	old_mediach,0x47e.w
	move.w	(sp)+,sr
	rts

;----------------------------------------------------------
; i32 ide_critic(i16 err, i16 dev)
;	d0 = err, d1 = dev
;----------------------------------------------------------
ide_critic:
	movem.l	d2/a2,-(sp)
	move.w	d1,-(sp)
	move.w	d0,-(sp)
	movea.l	0x404.w,a0
	jsr		(a0)
	addq.l	#4,sp
	movem.l	(sp)+,d2/a2
	rts

;----------------------------------------------------------
; ide_dummy_ptermres_for_magic
;	force MagiC to pick up on _bufl change
;----------------------------------------------------------
ide_dummy_ptermres_for_magic:
	clr.w	-(sp)
	move.l	#256,-(sp)
	move.w	#0x31,-(sp)
	trap	#1

;----------------------------------------------------------
; long Rwabs(i16 rw, void* buf, i16 cnt, i16 recnr, i16 dev, i32 lrecnr)
;----------------------------------------------------------
	DC.B "XBRA"
	DC.B "RAVN"
old_rw:
	DC.L 0
new_rw:
	move.w	14(sp),d0			; dev
	btst	#3,5(sp)			; physical?
	bne.b	.1
	cmp.w	#32,d0
	bcc.b	.9
	move.l	ide_drvmap,d1
	btst	d0,d1
	beq.b	.9
	bra.b	.2
.1:	sub.w	#18,d0				; ide physical units 18-25
	bcs.b	.9
	cmp.w	#8,d0
	bcc.b	.9
	move.b	ide_unitmap,d1
	btst	d0,d1
	beq.b	.9
.2:	movem.l	d2/a2,-(sp)
	lea		12(sp),a0
	bsr		ide_hdv_rw
	movem.l	(sp)+,d2/a2
	rts
.9:	movea.l	old_rw(pc),a0
	jmp		(a0)

;----------------------------------------------------------
; BPB* Getbpb(i16 dev)
;----------------------------------------------------------
	DC.B "XBRA"
	DC.B "RAVN"
old_bpb:
	DC.L 0
new_bpb:
	move.w	4(sp),d0
	cmp.w	#32,d0
	bcc.b	.9
	move.l	ide_drvmap,d1
	btst	d0,d1
	beq.b	.9
	movem.l	d2/a2,-(sp)
	bsr		ide_hdv_bpb
	movem.l	(sp)+,d2/a2
	rts
.9:	movea.l	old_bpb(pc),a0
	jmp		(a0)

;----------------------------------------------------------
; long Mediach(i16 dev)
;----------------------------------------------------------
	DC.B "XBRA"
	DC.B "RAVN"
old_mediach:
	DC.L 0
new_mediach:
	move.w	4(sp),d0
	cmp.w	#32,d0
	bcc.b	.9
	move.l	ide_drvmap,d1
	btst	d0,d1
	beq.b	.9
	movem.l	d2/a2,-(sp)
	bsr		ide_hdv_mediach
	movem.l	(sp)+,d2/a2
	rts
.9:	movea.l	old_mediach(pc),a0
	jmp		(a0)

;----------------------------------------------------------
; long xhdi(u16 opcode, ...)
;	all registers but d0 preserved
;----------------------------------------------------------
	DC.L	0x27011992
ide_xhdi:
	movem.l	d1-d2/a0-a2,-(sp)
	lea		24(sp),a0
	bsr		xhdi_handler
	movem.l	(sp)+,d1-d2/a0-a2
	rts

;----------------------------------------------------------
; i16 ide_probe(void* addr)
;	a0 = address
;	returns 1 if a byte read succeeds, 0 on bus error
;----------------------------------------------------------
ide_probe:
	move.w	sr,-(sp)
	or.w	#0x0700,sr
	dc.l	0x4e7a9801			; movec vbr,a1
	move.l	8(a1),-(sp)
	move.l	#.2,8(a1)
	move.l	sp,probe_sp
	moveq.l	#0,d0
	nop
	tst.b	(a0)
	nop
	moveq.l	#1,d0
.1:	move.l	(sp)+,8(a1)
	move.w	(sp)+,sr
	rts
.2:	move.l	probe_sp,sp
	bra.b	.1

;----------------------------------------------------------
; void ide_delay400(void* altstatus)
;	four alt-status reads, the usual ata 400ns delay
;----------------------------------------------------------
ide_delay400:
	tst.b	(a0)
	tst.b	(a0)
	tst.b	(a0)
	tst.b	(a0)
	rts

;----------------------------------------------------------
; one 512 byte sector
;	a0 = data register
;	a1 = buffer
;----------------------------------------------------------
ide_rdsec:
	moveq.l	#7,d0
.1:	move.l	(a0),(a1)+
	move.l	(a0),(a1)+
	move.l	(a0),(a1)+
	move.l	(a0),(a1)+
	move.l	(a0),(a1)+
	move.l	(a0),(a1)+
	move.l	(a0),(a1)+
	move.l	(a0),(a1)+
	move.l	(a0),(a1)+
	move.l	(a0),(a1)+
	move.l	(a0),(a1)+
	move.l	(a0),(a1)+
	move.l	(a0),(a1)+
	move.l	(a0),(a1)+
	move.l	(a0),(a1)+
	move.l	(a0),(a1)+
	dbra	d0,.1
	rts

ide_wrsec:
	moveq.l	#7,d0
.1:	move.l	(a1)+,(a0)
	move.l	(a1)+,(a0)
	move.l	(a1)+,(a0)
	move.l	(a1)+,(a0)
	move.l	(a1)+,(a0)
	move.l	(a1)+,(a0)
	move.l	(a1)+,(a0)
	move.l	(a1)+,(a0)
	move.l	(a1)+,(a0)
	move.l	(a1)+,(a0)
	move.l	(a1)+,(a0)
	move.l	(a1)+,(a0)
	move.l	(a1)+,(a0)
	move.l	(a1)+,(a0)
	move.l	(a1)+,(a0)
	move.l	(a1)+,(a0)
	dbra	d0,.1
	rts

ide_rdsec_swap:
	moveq.l	#31,d0
.1:	move.l	(a0),d1
	rol.w	#8,d1
	swap	d1
	rol.w	#8,d1
	swap	d1
	move.l	d1,(a1)+
	move.l	(a0),d1
	rol.w	#8,d1
	swap	d1
	rol.w	#8,d1
	swap	d1
	move.l	d1,(a1)+
	move.l	(a0),d1
	rol.w	#8,d1
	swap	d1
	rol.w	#8,d1
	swap	d1
	move.l	d1,(a1)+
	move.l	(a0),d1
	rol.w	#8,d1
	swap	d1
	rol.w	#8,d1
	swap	d1
	move.l	d1,(a1)+
	dbra	d0,.1
	rts

ide_wrsec_swap:
	moveq.l	#31,d0
.1:	move.l	(a1)+,d1
	rol.w	#8,d1
	swap	d1
	rol.w	#8,d1
	swap	d1
	move.l	d1,(a0)
	move.l	(a1)+,d1
	rol.w	#8,d1
	swap	d1
	rol.w	#8,d1
	swap	d1
	move.l	d1,(a0)
	move.l	(a1)+,d1
	rol.w	#8,d1
	swap	d1
	rol.w	#8,d1
	swap	d1
	move.l	d1,(a0)
	move.l	(a1)+,d1
	rol.w	#8,d1
	swap	d1
	rol.w	#8,d1
	swap	d1
	move.l	d1,(a0)
	dbra	d0,.1
	rts

;----------------------------------------------------------
	.BSS
probe_sp:	ds.l	1

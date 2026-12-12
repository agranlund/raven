;-------------------------------------------------------------------------------
; rvsnd pcm
; (c)2026 Anders Granlund
;-------------------------------------------------------------------------------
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
;-------------------------------------------------------------------------------


; todo: linear-interpolation versions of all the converters.
;       nn vs li picked by setting in rvsnd.inf where
;       default should probably be li

    .text

    .export pcm_InstallTimerC

    .export pcmconv_m8_m8
    .export pcmconv_s8_m8
    .export pcmconv_s8_s8
    .export pcmconv_m16be_m8
    .export pcmconv_s16be_m8
    .export pcmconv_s16be_s8
    .export pcmconv_m16le_m8
    .export pcmconv_s16le_m8
    .export pcmconv_s16le_s8
    .export pcmconv_m16be_m16be
    .export pcmconv_m16le_m16le
    .export pcmconv_m16be_m16le
    .export pcmconv_m16le_m16be
    .export pcmconv_s16be_s16be
    .export pcmconv_s16le_s16le
    .export pcmconv_s16be_s16le
    .export pcmconv_s16le_s16be
    .export pcmconv_s16be_m16be
    .export pcmconv_s16le_m16le
    .export pcmconv_s16be_m16le
    .export pcmconv_s16le_m16be

    .export pcmconv_m8_m8_li

    .include "pcmtypes.i"

;----------------------------------------------------------
; TimerC
;----------------------------------------------------------
flg_timerc:
    dc.l 0x00000000
fun_timerc:
    dc.l 0x00000000
	dc.b "XBRA"
	dc.b "RSND"
old_timerc:
	dc.l 0x0114
new_timerc:
    movem.l d0-d2/a0-a2,-(sp)

    ; run old timerc
    ; re-enables timerc interrupt when done
    move.w  24(sp),d0
    move.l  old_timerc,a0
    and.w   #$0700,d0
    move.w  #$114,-(sp)
    or.w    #$2000,d0 
    pea     .1(pc)
    move.w  d0,-(sp)
    jmp     (a0)

    ; run custom callback if we're not in it already
.1: tas     flg_timerc
    movea.l fun_timerc,a0
    bne.b   .2
    jsr     (a0)
    clr.b   flg_timerc

.2: movem.l (sp)+,d0-d2/a0-a2
    rte

pcm_InstallTimerC:
    move.w  sr,d1
    or.w    #$2700,sr
    move.l  a0,fun_timerc
    move.l  $114,old_timerc
    move.l  #new_timerc,$114
    move.w  d1,sr
    rts

;----------------------------------------------------------
; 8 -> 8
;----------------------------------------------------------
pcmconv_m8_m8:
    movem.l d2-d6/a2,-(sp)
    movea.l PCMS_SRC_RD(a1),a2
    move.l  PCMS_ACC_POS(a1),d1
    move.l  PCMS_ACC_STEP(a1),d2
    move.l  d2,d6
    swap    d6
    move.b  PCMS_SIGN(a1),d3
    moveq   #0,d4
    bra.b   .2
.1: move.b  0(a2,d4.w),d5
    eor.b   d3,d5
    move.b  d5,(a0)+
    add.w   d2,d1
    addx.w  d6,d4
.2: dbf.w   d0,.1
    adda.w  d4,a2
    move.l  a2,PCMS_SRC_RD(a1)
    and.l   #$ffff,d1
    move.l  d1,PCMS_ACC_POS(a1)
    movem.l (sp)+,d2-d6/a2
    rts

pcmconv_s8_m8:
    movem.l d2-d7/a2,-(sp)
    movea.l PCMS_SRC_RD(a1),a2
    move.l  PCMS_ACC_POS(a1),d1
    move.l  PCMS_ACC_STEP(a1),d2
    move.l  d2,d6
    swap    d6
    move.b  PCMS_SIGN(a1),d3
    moveq   #0,d4
    btst    #2,PCMS_SRC_FMT+1(a1)
    beq.b   .2
    bra.b   .4
.1: move.b  0(a2,d4.w*2),d5
    add.b   1(a2,d4.w*2),d5
    roxr.b  #1,d5
    eor.b   d3,d5
    move.b  d5,(a0)+
    add.w   d2,d1
    addx.w  d6,d4
.2: dbf.w   d0,.1
    bra.b   .5
.3: move.b  0(a2,d4.w*2),d5
    ext.w   d5
    move.b  1(a2,d4.w*2),d7
    ext.w   d7
    add.w   d7,d5
    asr.w   #1,d5
    eor.b   d3,d5
    move.b  d5,(a0)+
    add.w   d2,d1
    addx.w  d6,d4
.4: dbf.w   d0,.3
.5: ext.l   d4
    lea     0(a2,d4.l*2),a2
    move.l  a2,PCMS_SRC_RD(a1)
    and.l   #$ffff,d1
    move.l  d1,PCMS_ACC_POS(a1)
    movem.l (sp)+,d2-d7/a2
    rts

pcmconv_s8_s8:
    movem.l d2-d6/a2,-(sp)
    movea.l PCMS_SRC_RD(a1),a2
    move.l  PCMS_ACC_POS(a1),d1
    move.l  PCMS_ACC_STEP(a1),d2
    move.l  d2,d6
    swap    d6
    move.b  PCMS_SIGN(a1),d3
    moveq   #0,d4
    bra.b   .2
.1: move.b  0(a2,d4.w*2),d5
    eor.b   d3,d5
    move.b  d5,(a0)+
    move.b  1(a2,d4.w*2),d5
    eor.b   d3,d5
    move.b  d5,(a0)+
    add.w   d2,d1
    addx.w  d6,d4
.2: dbf.w   d0,.1
    ext.l   d4
    lea     0(a2,d4.l*2),a2
    move.l  a2,PCMS_SRC_RD(a1)
    and.l   #$ffff,d1
    move.l  d1,PCMS_ACC_POS(a1)
    movem.l (sp)+,d2-d6/a2
    rts

;----------------------------------------------------------
; 16 be -> 8
;----------------------------------------------------------
pcmconv_m16be_m8:
    movem.l d2-d6/a2,-(sp)
    movea.l PCMS_SRC_RD(a1),a2
    move.l  PCMS_ACC_POS(a1),d1
    move.l  PCMS_ACC_STEP(a1),d2
    move.l  d2,d6
    swap    d6
    move.b  PCMS_SIGN(a1),d3
    moveq   #0,d4
    bra.b   .2
.1: move.b  0(a2,d4.w*2),d5
    eor.b   d3,d5
    move.b  d5,(a0)+
    add.w   d2,d1
    addx.w  d6,d4
.2: dbf.w   d0,.1
    ext.l   d4
    lea     0(a2,d4.l*2),a2
    move.l  a2,PCMS_SRC_RD(a1)
    and.l   #$ffff,d1
    move.l  d1,PCMS_ACC_POS(a1)
    movem.l (sp)+,d2-d6/a2
    rts

pcmconv_s16be_m8:
    movem.l d2-d7/a2,-(sp)
    movea.l PCMS_SRC_RD(a1),a2
    move.l  PCMS_ACC_POS(a1),d1
    move.l  PCMS_ACC_STEP(a1),d2
    move.l  d2,d6
    swap    d6
    move.b  PCMS_SIGN(a1),d3
    moveq   #0,d4
    btst    #2,PCMS_SRC_FMT+1(a1)
    beq.b   .2
    bra.b   .4
.1: move.b  0(a2,d4.w*4),d5
    add.b   2(a2,d4.w*4),d5
    roxr.b  #1,d5
    eor.b   d3,d5
    move.b  d5,(a0)+
    add.w   d2,d1
    addx.w  d6,d4
.2: dbf.w   d0,.1
    bra.b   .5
.3: move.b  0(a2,d4.w*4),d5
    ext.w   d5
    move.b  2(a2,d4.w*4),d7
    ext.w   d7
    add.w   d7,d5
    asr.w   #1,d5
    eor.b   d3,d5
    move.b  d5,(a0)+
    add.w   d2,d1
    addx.w  d6,d4
.4: dbf.w   d0,.3
.5: ext.l   d4
    lea     0(a2,d4.l*4),a2
    move.l  a2,PCMS_SRC_RD(a1)
    and.l   #$ffff,d1
    move.l  d1,PCMS_ACC_POS(a1)
    movem.l (sp)+,d2-d7/a2
    rts

pcmconv_s16be_s8:
    movem.l d2-d6/a2,-(sp)
    movea.l PCMS_SRC_RD(a1),a2
    move.l  PCMS_ACC_POS(a1),d1
    move.l  PCMS_ACC_STEP(a1),d2
    move.l  d2,d6
    swap    d6
    move.b  PCMS_SIGN(a1),d3
    moveq   #0,d4
    bra.b   .2
.1: move.b  0(a2,d4.w*4),d5
    eor.b   d3,d5
    move.b  d5,(a0)+
    move.b  2(a2,d4.w*4),d5
    eor.b   d3,d5
    move.b  d5,(a0)+
    add.w   d2,d1
    addx.w  d6,d4
.2: dbf.w   d0,.1
    ext.l   d4
    lea     0(a2,d4.l*4),a2
    move.l  a2,PCMS_SRC_RD(a1)
    and.l   #$ffff,d1
    move.l  d1,PCMS_ACC_POS(a1)
    movem.l (sp)+,d2-d6/a2
    rts

;----------------------------------------------------------
; 16 le -> 8
;----------------------------------------------------------
pcmconv_m16le_m8:
    movem.l d2-d6/a2,-(sp)
    movea.l PCMS_SRC_RD(a1),a2
    move.l  PCMS_ACC_POS(a1),d1
    move.l  PCMS_ACC_STEP(a1),d2
    move.l  d2,d6
    swap    d6
    move.b  PCMS_SIGN(a1),d3
    moveq   #0,d4
    bra.b   .2
.1: move.b  1(a2,d4.w*2),d5
    eor.b   d3,d5
    move.b  d5,(a0)+
    add.w   d2,d1
    addx.w  d6,d4
.2: dbf.w   d0,.1
    ext.l   d4
    lea     0(a2,d4.l*2),a2
    move.l  a2,PCMS_SRC_RD(a1)
    and.l   #$ffff,d1
    move.l  d1,PCMS_ACC_POS(a1)
    movem.l (sp)+,d2-d6/a2
    rts

pcmconv_s16le_m8:
    movem.l d2-d7/a2,-(sp)
    movea.l PCMS_SRC_RD(a1),a2
    move.l  PCMS_ACC_POS(a1),d1
    move.l  PCMS_ACC_STEP(a1),d2
    move.l  d2,d6
    swap    d6
    move.b  PCMS_SIGN(a1),d3
    moveq   #0,d4
    btst    #2,PCMS_SRC_FMT+1(a1)
    beq.b   .2
    bra.b   .4
.1: move.b  1(a2,d4.w*4),d5
    add.b   3(a2,d4.w*4),d5
    roxr.b  #1,d5
    eor.b   d3,d5
    move.b  d5,(a0)+
    add.w   d2,d1
    addx.w  d6,d4
.2: dbf.w   d0,.1
    bra.b   .5
.3: move.b  1(a2,d4.w*4),d5
    ext.w   d5
    move.b  3(a2,d4.w*4),d7
    ext.w   d7
    add.w   d7,d5
    asr.w   #1,d5
    eor.b   d3,d5
    move.b  d5,(a0)+
    add.w   d2,d1
    addx.w  d6,d4
.4: dbf.w   d0,.3
.5: ext.l   d4
    lea     0(a2,d4.l*4),a2
    move.l  a2,PCMS_SRC_RD(a1)
    and.l   #$ffff,d1
    move.l  d1,PCMS_ACC_POS(a1)
    movem.l (sp)+,d2-d7/a2
    rts

pcmconv_s16le_s8:
    movem.l d2-d6/a2,-(sp)
    movea.l PCMS_SRC_RD(a1),a2
    move.l  PCMS_ACC_POS(a1),d1
    move.l  PCMS_ACC_STEP(a1),d2
    move.l  d2,d6
    swap    d6
    move.b  PCMS_SIGN(a1),d3
    moveq   #0,d4
    bra.b   .2
.1: move.b  1(a2,d4.w*4),d5
    eor.b   d3,d5
    move.b  d5,(a0)+
    move.b  3(a2,d4.w*4),d5
    eor.b   d3,d5
    move.b  d5,(a0)+
    add.w   d2,d1
    addx.w  d6,d4
.2: dbf.w   d0,.1
    ext.l   d4
    lea     0(a2,d4.l*4),a2
    move.l  a2,PCMS_SRC_RD(a1)
    and.l   #$ffff,d1
    move.l  d1,PCMS_ACC_POS(a1)
    movem.l (sp)+,d2-d6/a2
    rts

;----------------------------------------------------------
; 16 -> 16
;----------------------------------------------------------
pcmconv_m16be_m16be:
pcmconv_m16le_m16le:
    movem.l d2-d6/a2,-(sp)
    movea.l PCMS_SRC_RD(a1),a2
    move.l  PCMS_ACC_POS(a1),d1
    move.l  PCMS_ACC_STEP(a1),d2
    move.l  d2,d6
    swap    d6
    moveq   #0,d3
    move.b  PCMS_SIGN(a1),d3
    moveq   #0,d5
    btst    #3,PCMS_DST_FMT+1(a1)
    seq     d5
    and.w   #8,d5
    lsl.w   d5,d3
    moveq   #0,d4
    bra.b   .2
.1: move.w  0(a2,d4.w*2),d5
    eor.w   d3,d5
    move.w  d5,(a0)+
    add.w   d2,d1
    addx.w  d6,d4
.2: dbf.w   d0,.1
    ext.l   d4
    lea     0(a2,d4.l*2),a2
    move.l  a2,PCMS_SRC_RD(a1)
    and.l   #$ffff,d1
    move.l  d1,PCMS_ACC_POS(a1)
    movem.l (sp)+,d2-d6/a2
    rts

pcmconv_m16be_m16le:
pcmconv_m16le_m16be:
    movem.l d2-d6/a2,-(sp)
    movea.l PCMS_SRC_RD(a1),a2
    move.l  PCMS_ACC_POS(a1),d1
    move.l  PCMS_ACC_STEP(a1),d2
    move.l  d2,d6
    swap    d6
    moveq   #0,d3
    move.b  PCMS_SIGN(a1),d3
    moveq   #0,d5
    btst    #3,PCMS_DST_FMT+1(a1)
    seq     d5
    and.w   #8,d5
    lsl.w   d5,d3
    moveq   #0,d4
    bra.b   .2
.1: move.w  0(a2,d4.w*2),d5
    ror.w   #8,d5
    eor.w   d3,d5
    move.w  d5,(a0)+
    add.w   d2,d1
    addx.w  d6,d4
.2: dbf.w   d0,.1
    ext.l   d4
    lea     0(a2,d4.l*2),a2
    move.l  a2,PCMS_SRC_RD(a1)
    and.l   #$ffff,d1
    move.l  d1,PCMS_ACC_POS(a1)
    movem.l (sp)+,d2-d6/a2
    rts

pcmconv_s16be_m16be:
    movem.l d2-d7/a2,-(sp)
    movea.l PCMS_SRC_RD(a1),a2
    move.l  PCMS_ACC_POS(a1),d1
    move.l  PCMS_ACC_STEP(a1),d2
    move.l  d2,d6
    swap    d6
    moveq   #0,d3
    move.b  PCMS_SIGN(a1),d3
    lsl.w   #8,d3
    moveq   #0,d4
    btst    #2,PCMS_SRC_FMT+1(a1)
    beq.b   .2
    bra.b   .4
.1: move.w  0(a2,d4.w*4),d5
    add.w   2(a2,d4.w*4),d5
    roxr.w  #1,d5
    eor.w   d3,d5
    move.w  d5,(a0)+
    add.w   d2,d1
    addx.w  d6,d4
.2: dbf.w   d0,.1
    bra.b   .5
.3: move.w  0(a2,d4.w*4),d5
    ext.l   d5
    move.w  2(a2,d4.w*4),d7
    ext.l   d7
    add.l   d7,d5
    asr.l   #1,d5
    eor.w   d3,d5
    move.w  d5,(a0)+
    add.w   d2,d1
    addx.w  d6,d4
.4: dbf.w   d0,.3
.5: ext.l   d4
    lea     0(a2,d4.l*4),a2
    move.l  a2,PCMS_SRC_RD(a1)
    and.l   #$ffff,d1
    move.l  d1,PCMS_ACC_POS(a1)
    movem.l (sp)+,d2-d7/a2
    rts

pcmconv_s16be_s16be:
pcmconv_s16le_s16le:
    movem.l d2-d6/a2,-(sp)
    movea.l PCMS_SRC_RD(a1),a2
    move.l  PCMS_ACC_POS(a1),d1
    move.l  PCMS_ACC_STEP(a1),d2
    move.l  d2,d6
    swap    d6
    moveq   #0,d3
    move.b  PCMS_SIGN(a1),d3
    moveq   #0,d5
    btst    #3,PCMS_DST_FMT+1(a1)
    seq     d5
    and.w   #8,d5
    lsl.w   d5,d3
    move.w  d3,d5
    swap    d3
    move.w  d5,d3
    moveq   #0,d4
    bra.b   .2
.1: move.l  0(a2,d4.w*4),d5
    eor.l   d3,d5
    move.l  d5,(a0)+
    add.w   d2,d1
    addx.w  d6,d4
.2: dbf.w   d0,.1
    ext.l   d4
    lea     0(a2,d4.l*4),a2
    move.l  a2,PCMS_SRC_RD(a1)
    and.l   #$ffff,d1
    move.l  d1,PCMS_ACC_POS(a1)
    movem.l (sp)+,d2-d6/a2
    rts

pcmconv_s16be_s16le:
pcmconv_s16le_s16be:
    movem.l d2-d6/a2,-(sp)
    movea.l PCMS_SRC_RD(a1),a2
    move.l  PCMS_ACC_POS(a1),d1
    move.l  PCMS_ACC_STEP(a1),d2
    move.l  d2,d6
    swap    d6
    moveq   #0,d3
    move.b  PCMS_SIGN(a1),d3
    moveq   #0,d5
    btst    #3,PCMS_DST_FMT+1(a1)
    seq     d5
    and.w   #8,d5
    lsl.w   d5,d3
    move.w  d3,d5
    swap    d3
    move.w  d5,d3
    moveq   #0,d4
    bra.b   .2
.1: move.l  0(a2,d4.w*4),d5
    ror.w   #8,d5
    swap    d5
    ror.w   #8,d5
    swap    d5
    eor.l   d3,d5
    move.l  d5,(a0)+
    add.w   d2,d1
    addx.w  d6,d4
.2: dbf.w   d0,.1
    ext.l   d4
    lea     0(a2,d4.l*4),a2
    move.l  a2,PCMS_SRC_RD(a1)
    and.l   #$ffff,d1
    move.l  d1,PCMS_ACC_POS(a1)
    movem.l (sp)+,d2-d6/a2
    rts

pcmconv_s16le_m16le:
    movem.l d2-d7/a2,-(sp)
    movea.l PCMS_SRC_RD(a1),a2
    move.l  PCMS_ACC_POS(a1),d1
    move.l  PCMS_ACC_STEP(a1),d2
    move.l  d2,d6
    swap    d6
    moveq   #0,d3
    move.b  PCMS_SIGN(a1),d3
    moveq   #0,d4
    btst    #2,PCMS_SRC_FMT+1(a1)
    beq.b   .2
    bra.b   .4
.1: move.w  0(a2,d4.w*4),d5
    ror.w   #8,d5
    move.w  2(a2,d4.w*4),d7
    ror.w   #8,d7
    add.w   d7,d5
    roxr.w  #1,d5
    ror.w   #8,d5
    eor.w   d3,d5
    move.w  d5,(a0)+
    add.w   d2,d1
    addx.w  d6,d4
.2: dbf.w   d0,.1
    bra.b   .5
.3: move.w  0(a2,d4.w*4),d5
    ror.w   #8,d5
    ext.l   d5
    move.w  2(a2,d4.w*4),d7
    ror.w   #8,d7
    ext.l   d7
    add.l   d7,d5
    asr.l   #1,d5
    ror.w   #8,d5
    eor.w   d3,d5
    move.w  d5,(a0)+
    add.w   d2,d1
    addx.w  d6,d4
.4: dbf.w   d0,.3
.5: ext.l   d4
    lea     0(a2,d4.l*4),a2
    move.l  a2,PCMS_SRC_RD(a1)
    and.l   #$ffff,d1
    move.l  d1,PCMS_ACC_POS(a1)
    movem.l (sp)+,d2-d7/a2
    rts

pcmconv_s16be_m16le:
    movem.l d2-d7/a2,-(sp)
    movea.l PCMS_SRC_RD(a1),a2
    move.l  PCMS_ACC_POS(a1),d1
    move.l  PCMS_ACC_STEP(a1),d2
    move.l  d2,d6
    swap    d6
    moveq   #0,d3
    move.b  PCMS_SIGN(a1),d3
    moveq   #0,d4
    btst    #2,PCMS_SRC_FMT+1(a1)
    beq.b   .2
    bra.b   .4
.1: move.w  0(a2,d4.w*4),d5
    add.w   2(a2,d4.w*4),d5
    roxr.w  #1,d5
    ror.w   #8,d5
    eor.w   d3,d5
    move.w  d5,(a0)+
    add.w   d2,d1
    addx.w  d6,d4
.2: dbf.w   d0,.1
    bra.b   .5
.3: move.w  0(a2,d4.w*4),d5
    ext.l   d5
    move.w  2(a2,d4.w*4),d7
    ext.l   d7
    add.l   d7,d5
    asr.l   #1,d5
    ror.w   #8,d5
    eor.w   d3,d5
    move.w  d5,(a0)+
    add.w   d2,d1
    addx.w  d6,d4
.4: dbf.w   d0,.3
.5: ext.l   d4
    lea     0(a2,d4.l*4),a2
    move.l  a2,PCMS_SRC_RD(a1)
    and.l   #$ffff,d1
    move.l  d1,PCMS_ACC_POS(a1)
    movem.l (sp)+,d2-d7/a2
    rts

pcmconv_s16le_m16be:
    movem.l d2-d7/a2,-(sp)
    movea.l PCMS_SRC_RD(a1),a2
    move.l  PCMS_ACC_POS(a1),d1
    move.l  PCMS_ACC_STEP(a1),d2
    move.l  d2,d6
    swap    d6
    moveq   #0,d3
    move.b  PCMS_SIGN(a1),d3
    lsl.w   #8,d3
    moveq   #0,d4
    btst    #2,PCMS_SRC_FMT+1(a1)
    beq.b   .2
    bra.b   .4
.1: move.w  0(a2,d4.w*4),d5
    ror.w   #8,d5
    move.w  2(a2,d4.w*4),d7
    ror.w   #8,d7
    add.w   d7,d5
    roxr.w  #1,d5
    eor.w   d3,d5
    move.w  d5,(a0)+
    add.w   d2,d1
    addx.w  d6,d4
.2: dbf.w   d0,.1
    bra.b   .5
.3: move.w  0(a2,d4.w*4),d5
    ror.w   #8,d5
    ext.l   d5
    move.w  2(a2,d4.w*4),d7
    ror.w   #8,d7
    ext.l   d7
    add.l   d7,d5
    asr.l   #1,d5
    eor.w   d3,d5
    move.w  d5,(a0)+
    add.w   d2,d1
    addx.w  d6,d4
.4: dbf.w   d0,.3
.5: ext.l   d4
    lea     0(a2,d4.l*4),a2
    move.l  a2,PCMS_SRC_RD(a1)
    and.l   #$ffff,d1
    move.l  d1,PCMS_ACC_POS(a1)
    movem.l (sp)+,d2-d7/a2
    rts

;----------------------------------------------------------
; linear interpolation, step < 2.0
; src[-1] comes from PCMS_SRC_LAST.
;
; step < 1.0:
;   out = b + delta * (frac - 1.0), b = src[i], delta = src[i] - src[i-1]
;   b is held in dst representation, delta in signed.
;   taps are only reloaded when frac carries.
;
; step 1.0 - 2.0:
;   out = a + delta * frac, a = src[i-1], delta = src[i] - src[i-1]
;   both taps reloaded every output.
;----------------------------------------------------------
pcmconv_m8_m8_li:
    movem.l d2-d7/a2,-(sp)
    movea.l PCMS_SRC_RD(a1),a2
    move.l  PCMS_ACC_POS(a1),d1
    move.l  PCMS_ACC_STEP(a1),d2
    move.l  d2,d6
    swap    d6
    moveq   #0,d4
    tst.w   d6
    bne.b   .6
    sub.l   #$10000,d1
    btst    #2,PCMS_DST_FMT+1(a1)
    seq     d3
    and.b   #$80,d3
    move.b  PCMS_SRC_LAST(a1),d6
    add.b   PCMS_SIGN(a1),d6
    bra.b   .3
.2: move.b  d6,d5
    eor.b   d3,d5
    ext.w   d5
    move.b  0(a2,d4.w),d6
    add.b   PCMS_SIGN(a1),d6
    move.b  d6,d7
    eor.b   d3,d7
    ext.w   d7
    sub.w   d5,d7
    ext.l   d7
.1: move.l  d7,d5
    muls.l  d1,d5
    swap    d5
    add.b   d6,d5
    move.b  d5,(a0)+
    add.w   d2,d1
    dbcs.w  d0,.1
    bcc.b   .4
    addq.w  #1,d4
.3: dbf.w   d0,.2
.4: tst.w   d4
    beq.b   .5
    move.b  -1(a2,d4.w),PCMS_SRC_LAST(a1)
    adda.w  d4,a2
    move.l  a2,PCMS_SRC_RD(a1)
.5: and.l   #$ffff,d1
    move.l  d1,PCMS_ACC_POS(a1)
    movem.l (sp)+,d2-d7/a2
    rts
.6: btst    #2,PCMS_SRC_FMT+1(a1)
    seq     d3
    and.b   #$80,d3
    move.b  PCMS_SRC_LAST(a1),d5
    dbf.w   d0,.8
    bra.b   .4
.7: move.b  -1(a2,d4.w),d5
.8: eor.b   d3,d5
    ext.w   d5
    move.b  0(a2,d4.w),d7
    eor.b   d3,d7
    ext.w   d7
    sub.w   d5,d7
    ext.l   d7
    muls.l  d1,d7
    swap    d7
    add.b   d5,d7
    eor.b   d3,d7
    add.b   PCMS_SIGN(a1),d7
    move.b  d7,(a0)+
    add.w   d2,d1
    addx.w  d6,d4
    dbf.w   d0,.7
    bra.b   .4

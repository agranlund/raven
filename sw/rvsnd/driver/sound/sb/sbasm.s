;-------------------------------------------------------------------------------
; rvsnd : isa soundblaster driver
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

    .include "..\..\..\core\pcmtypes.i"

    .export sb_irq_prepare
    .export sb_irq_mfp1_timera
    .export sb_irq_mfp2_timera

    .xref wss_irq
    .export wss_irq_mfp1_timera
    .export wss_irq_mfp2_timera

;-------------------------------------------------------------------------------
; soundblaster direct-dac
;-------------------------------------------------------------------------------

sb_bufinfo:
    dc.l 0
sb_dspinfo:
    dc.l 0

;void sb_irq_prepare(uint32_t* bufinfo, uint8_t* sbdsp)
sb_irq_prepare:
    move.w  sr,d0
    move.w  #$2700,sr
    move.l  a0,sb_bufinfo
    move.l  a1,sb_dspinfo
    move.w  d0,sr
    rts

sb_irq_mfp2_timera:
    movem.l d0/a0-a1,-(sp)

    move.l  sb_bufinfo(pc),a0
    ; a0 +  0 = dst_buf
    ; a0 +  4 = dst_mask
    ; a0 +  8 = dst_rd
    ; a0 + 12 = dst_wr

    move.l  8(a0),d0            ; d0 = rd
    cmp.l   12(a0),d0
    bcc.b   .3
    and.l   4(a0),d0            ; d0 = rd & (size - 1)
    move.l  (a0),a1             ; a1 = buf
    addq.l  #1,8(a0)            ; rd++
    add.l   d0,a1               ; a1 = &buf[rd & (size - 1)]
    move.l  sb_dspinfo(pc),a0   ; a0 = dsp
.1: nop
    btst.b  #7,(a0)             ; wait cmd ready
    bne.b   .1
    move.b  #$10,(a0)           ; direct-dac command
    move.b  (a1),d0             ; fetch sample
.2: nop
    btst.b  #7,(a0)             ; wait dac ready
    bne.b   .2
    move.b  d0,(a0)             ; write sample
.3: movem.l (sp)+,d0/a0-a1
    move.b  #$df,$a0000a0f      ; clear mfp2 timerA in-service
    rte


sb_irq_mfp1_timera:
    movem.l d0/a0-a1,-(sp)

    move.l  sb_bufinfo(pc),a0
    ; a0 +  0 = dst_buf
    ; a0 +  4 = dst_mask
    ; a0 +  8 = dst_rd
    ; a0 + 12 = dst_wr

    move.l  8(a0),d0            ; d0 = rd
    cmp.l   12(a0),d0
    bcc.b   .3
    and.l   4(a0),d0            ; d0 = rd & (size - 1)
    move.l  (a0),a1             ; a1 = buf
    addq.l  #1,8(a0)            ; rd++
    add.l   d0,a1               ; a1 = &buf[rd & (size - 1)]
    move.l  sb_dspinfo(pc),a0   ; a0 = dsp
    move.b  (a1),d0             ; d0 = sample
.1: nop
    btst.b  #7,(a0)             ; wait cmd ready
    bne.b   .1
    move.b  #$10,(a0)           ; direct-dac command
    move.b  (a1),d0             ; fetch sample
.2: nop
    btst.b  #7,(a0)             ; wait dac ready
    bne.b   .2
    move.b  d0,(a0)             ; write sample
.3: movem.l (sp)+,d0/a0-a1
    move.b  #$df,$00fffa0f      ; clear mfp1 timerA in-service
    rte


;-------------------------------------------------------------------------------
; windows sound system pio
;-------------------------------------------------------------------------------

wss_irq_mfp2_timera:
    movem.l d0-d2/a0-a2,-(sp)
    jsr     wss_irq
    movem.l (sp)+,d0-d2/a0-a2
    move.b  #$df,$a0000a0f      ; clear mfp2 timerA in-service
    rte

wss_irq_mfp1_timera:
    movem.l d0-d2/a0-a2,-(sp)
    jsr     wss_irq
    movem.l (sp)+,d0-d2/a0-a2
    move.b  #$df,$00fffa0f      ; clear mfp1 timerA in-service
    rte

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

; offsets into pcm_stream_t, keep in sync with pcmtypes.h
PCMS_SRC_FMT    equ 0
PCMS_SRC_HZ     equ 2
PCMS_SRC_SHIFT  equ 4
PCMS_SRC_BEG    equ 6
PCMS_SRC_END    equ 10
PCMS_PND_BEG    equ 14
PCMS_PND_END    equ 18
PCMS_STATE      equ 22
PCMS_LOOP       equ 24
PCMS_CB         equ 26
PCMS_CONV       equ 30
PCMS_SRC_RD     equ 34
PCMS_SIGN       equ 38
PCMS_ACC_POS    equ 40
PCMS_ACC_STEP   equ 44
PCMS_SRC_LAST   equ 48
PCMS_DST_FMT    equ 52
PCMS_DST_SHIFT  equ 54
PCMS_DST_HZ     equ 56
PCMS_DST_CHUNK  equ 58
PCMS_DST_BUF    equ 60
PCMS_DST_MASK   equ 64
PCMS_DST_RD     equ 68
PCMS_DST_WR     equ 72
PCMS_DST_SIZE   equ 76
PCMS_DST_END    equ 80

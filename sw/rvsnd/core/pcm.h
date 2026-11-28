/*-------------------------------------------------------------------------------
 * rvsnd pcm
 * (c)2026 Anders Granlund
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

#ifndef _SYS_PCM_H_
#define _SYS_PCM_H_

#include "sys.h"
#include "driver.h"

#include "pcmtypes.h"

extern bool     pcm_Init(void);
extern void     pcm_SetTxDevice(rvdev_pcmtx_t* dev);
extern rvdev_pcmtx_t* pcm_GetTxDevice(void);

extern void     pcm_Play(uint16_t fmt, uint32_t hz, void* beg, void* end, bool loop);
extern void     pcm_Stop(void);
extern bool     pcm_IsPlaying(void);
extern void*    pcm_GetPos(void** beg, void** end);
extern void     pcm_Tick(void);
extern void     pcm_SetBuffer(void* beg, void* end);
extern void     pcm_SetLoop(bool loop);
extern void     pcm_SetCallback(pcm_cb_t fn);

#endif /* _SYS_MIDI_H_*/

/*-------------------------------------------------------------------------------
 * rvsnd falcon xbios wrapper
 * (c)2025 Anders Granlund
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

#include "sys.h"
#include "mint/falcon.h"
#include "mixer.h"
#include "pcm.h"

extern uint16_t xb_timera_block;
extern uint8_t xb_timera_enab;
extern uint8_t xb_timera_ctrl;
extern uint8_t xb_timera_data;
extern uint32_t xb_timera_func;

extern void xb_trigger_timera_shadow(uint16_t flags);
extern void xb_trigger_timera(uint16_t flags);
extern void xb_trigger_mfp7(uint16_t flags);
extern void xb_call_gsxb(void* fn, uint32_t flags);
extern uint8_t xb_timera_count;

#define XBDEBUG     1
#define XBDISABLE   0

#define XB_OK       0L          /* all good         */
#define XB_ERR      -1L         /* generic error    */
#define XB_BADR     -5L         /* bad request      */
#define XB_NODEV    -15L        /* unknown device   */
#define XB_BADARGS  -64L        /* range error      */

#define XB_FMT_SIGNED           0x1
#define XB_FMT_UNSIGNED         0x2
#define XB_FMT_BIGENDIAN        0x4
#define XB_FMT_LITTLEENDIAN     0x8
#define XB_FMT_SUPPORT_8BIT     (XB_FMT_SIGNED | XB_FMT_UNSIGNED)

/*
it appears very few programs care to set big/little source fmt
using sndcmd9, so the best we can do is to not advertise LE support at all...
ex: Aniplay sees 16LE support and assumes this is what is also default
other players ignore the caps and simply assumes 16BE is default.
*/
/*#define XB_FMT_SUPPORT_16BIT    (XB_FMT_SIGNED | XB_FMT_UNSIGNED | XB_FMT_BIGENDIAN | XB_FMT_LITTLEENDIAN)*/
#define XB_FMT_SUPPORT_16BIT    (XB_FMT_SIGNED | XB_FMT_UNSIGNED | XB_FMT_BIGENDIAN)

#define XB_MODE_MAX_PLAY        3
#define XB_MODE_MAX_REC         3

#define XB_CAUSE_PLAY           0x1


/* GSXB considers the data argument to be attenuation           */
/*   0 = least attenuation = highest volume                     */
/* 255 = most attenuation  = lowest volume                      */
/*                                                              */
/* TOS.HYP and MilanBlaster specifies this argument as Gain     */
/* I do not know if they mean 0 is <max> and 255 is <min>       */
/* If they don't then there could be a problem with GSXB doing  */
/* the exact opposite of MilanBlaster / what TOS.HYP says       */
/*                                                              */
/* If we're going to create a GSXB cookie to claim compatible   */
/* then we might want to do what GSXB does (right or wrong)     */

#define SNDCMD_IS_ATTENUATION IMPERSONATE_GSXB

/* Report external clock present */
/* Gpio bit1 = clock present, bit0 = 0 for 22.5792 / 1 for 24.576   */

#define XB_FAKE_EXTCLK 1

/* Buffptr offset ahead of hw position, fix for GEMJing and possibly others */
#define XB_BUFFPTR_LOOKAHEAD 4

/* todo: may or may not be temp, xbios should mostly talk to pcm system */
typedef struct {
    uint8_t gpiodir;
    uint8_t gpiodta;
    int8_t sndlock;
    int16_t mode;
    int8_t fmt[2];
    uint8_t clk;
    uint8_t prescale;
    uint8_t prescale_ste;
    uint8_t bufoper;
    uint8_t intbits;
    uint16_t directhz;
    uint16_t adderin;
    uint32_t intaddr;
    void* playbeg;
    void* playend;
} xb_vars_t;

xb_vars_t xbvars;

#if !XBDEBUG
#undef dprintf
#define dprintf(x)
#endif


#if XB_FAKE_EXTCLK
static const uint32_t xb_clk_table[3] = {98340L, 88200L, 125000L };
#else
static const uint32_t xb_clk_table[3] = {98340L, 98340L, 125000L };
#endif
static const uint8_t xb_prescale_table_ste[4] = { 15, 7, 3, 1 };

static void xb_reset(void) {
#if XB_FAKE_EXTCLK
    xbvars.gpiodta &= 0xfe;
#endif
    xbvars.mode = 0;
    xbvars.fmt[0] = XB_FMT_SIGNED;
    xbvars.fmt[1] = XB_FMT_SIGNED | XB_FMT_BIGENDIAN;
    xbvars.clk = CLK25M;
    xbvars.prescale = 0;
    xbvars.prescale_ste = PRE160;
    xbvars.bufoper = 0;
    xbvars.intbits = 0;
    xbvars.directhz = 0;
    xbvars.adderin = 0x41fe;
    xbvars.intaddr = 0;
    xbvars.playbeg = 0;
    xbvars.playend = 0;
    xb_timera_block = 0;
}

static void xb_trigger_gsxb(uint16_t flags) {
    if (xbvars.intaddr) {
        uint32_t d0 = (flags & PCM_CBFLAG_LOOP) ? 0x1L : 0x0L;
        if (xbvars.bufoper & SB_PLA_RPT) {
            d0 |= 0x2L;
        }
        xb_call_gsxb((void*)xbvars.intaddr, d0);
    }
}

void xb_Init(void) {
    xbvars.gpiodir = 0;
    xbvars.gpiodta = 0;
    xbvars.sndlock = 0;
    xb_reset();
}

static uint32_t xb_getclk(void) {
#if XB_FAKE_EXTCLK
    if ((xbvars.clk == CLKEXT) && (xbvars.gpiodta & 1)) {
        return 96000L;
    }
#endif
    return xb_clk_table[xbvars.clk];
}

static uint32_t xb_getrate(void) {
    if (xbvars.directhz) {
        return xbvars.directhz;
    }
    if (xbvars.prescale) {
        return xb_getclk() / (xbvars.prescale + 1);
    }
    return xb_clk_table[CLK25M] / (xb_prescale_table_ste[xbvars.prescale_ste] + 1);
}

static uint16_t xb_getformat(void) {
    uint16_t depth = (xbvars.mode & 1);
    uint16_t fmt = 0;
    if (depth) {
        fmt |= RVPCM_FMT_16BIT;
    }
    if (!(xbvars.mode & 2)) {
        fmt |= RVPCM_FMT_STEREO;
    }
    if (xbvars.fmt[depth] & XB_FMT_SIGNED) {
        fmt |= RVPCM_FMT_SIGNED;
    }
    if (xbvars.fmt[depth] & XB_FMT_LITTLEENDIAN) {
        fmt |= RVPCM_FMT_INTEL;
    }
    return fmt;
}

static bool xb_useShadowTimerA(void) {
    rvdev_pcmtx_t* dev = pcm_GetTxDevice();
    if (dev && (dev->flags & RVPCM_FLAG_TIMERA)) {
        return true;
    }
    return false;
}

/*------------------------------------------------------------------------------*/
/* $80 : locksnd                                                                */
/* locks the sound system to prevent it being used by other                     */
/* applications at the same time.                                               */
/*                                                                              */
/* If successful, the function returns the value 1.                             */
/* If already assigned then a negative value will be returned.                  */
/*------------------------------------------------------------------------------*/
int32_t xb_locksnd(void) {
    rvdev_pcmtx_t* dev;

    dprintf(("xb_locksnd (%d)\n", xbvars.sndlock));
#if XBDISABLE
    return SNDLOCKED;
#else

    /* already locked? */
    if (xbvars.sndlock) {
        return SNDLOCKED;
    }

    /* check for pcm device */
    /* also reject device without a stream funcptr, which is the 'none' device */
    dev = pcm_GetTxDevice();
    if ((dev == 0) || (dev->stream == 0)) {
        return SNDLOCKED;
    }

    /* lock and load */
#if XB_FAKE_EXTCLK
    xbvars.gpiodta &= 0xfe;
#endif
    xbvars.sndlock = 1;
    return 1L;
#endif
}

/*------------------------------------------------------------------------------*/
/* $81 : unlocksnd                                                              */
/* unlocks the sound system for use by other applications,                      */
/* after it has been locked previously.                                         */
/*                                                                              */
/* If successful, the function returns the value 0.                             */
/* If already available then a negative value will be returned.                 */
/*------------------------------------------------------------------------------*/
int32_t xb_unlocksnd(void) {
    dprintf(("xb_unlocksnd (%d)\n", xbvars.sndlock));
    if (!xbvars.sndlock) {
        return SNDNOTLOCK;
    }
    xb_timera_block = 0;
    xbvars.sndlock = 0;
    return 0L;
}

/*------------------------------------------------------------------------------*/
/* $82 : soundcmd                                                               */
/*------------------------------------------------------------------------------*/
typedef struct {int16_t mode; int16_t data; int32_t data2; } xb_soundcmd_args;
int32_t xb_soundcmd(xb_soundcmd_args* args) {
    bool enquire = (args->mode == 7) ? (args->data == SND_INQUIRE) : (args->data < 0);
    dprintf(("xb_soundcmd %04x %04x %08lx\n", args->mode, args->data, args->data2));
    switch (args->mode) {

        /*----------------------------------------------------------*/
        /* Falcon                                                   */
        /*----------------------------------------------------------*/

        /* Falcon output channel attenuation */
        case LTATTEN:
        case RTATTEN: {
            uint8_t val = (255 - (args->data & 0xff));
            if (!enquire) {
                mixer_SetValueById(SYSMIXER_ID_PCM, val);
            }
            return (255 - mixer_GetValueById(SYSMIXER_ID_PCM));
        }

        /* Falcon input channel gain */
        case LTGAIN:
        case RTGAIN: {
            uint8_t val = (args->data & 0xff);
            if (!enquire) {
                mixer_SetValueById(SYSMIXER_ID_MIC, val);
            }
            return mixer_GetValueById(SYSMIXER_ID_MIC);
        }

        /* enable/disable different mixer channels */
        case ADDERIN: {
            /*
            This mode is originally used to set the 16-bit ADDER to receive 
            its input from either sources specified in DATA.
            In GSXB, this mode is used to turn  on/off (Unmute/Mute)
            individual mixer channels, including the Master.

            Bit 0 - ADC
            Bit 1 - Stereo Mixer (Master)

            To be able to enable or disable the channels below, bit #14 has  to be set in DATA.
            If bit #14 is cleared, the below channels are unmodified.

            Bit 2 - Microphone In
            Bit 3 - FM Generator
            Bit 4 - Line In
            Bit 5 - CD In
            Bit 6 - Video/TV in
            Bit 7 - Aux1 In
            Bit 8 - PCM In                *** GSXB Only ***            
            */            
            if (!enquire) {
                xbvars.adderin = args->data;
            }
            return xbvars.adderin;
        }

        /* ADC input source */
        case ADCINPUT: {
            return 0;
        }

        /* prescale
        STE compatibility.
        data is taken as a prescaler if the prescaler set via devconnect has the value zero:
        0	Prescaler divides by 1280 (6.25 MHz)
        1	Prescaler divides by 640 (12.5 MHz)
        2	Prescaler divides by 320 (25 MHz)
        3	Prescaler divides by 160 (50 MHz)            
        */
        case SETPRESCALE: {
            if (!enquire && (args->data >= 0) && (args->data <= 3)) {
                xbvars.prescale_ste = (uint8_t)args->data;
            }
            return xbvars.prescale_ste;
        }

        /*----------------------------------------------------------*/
        /* MilanBlaster / GSXB extensions                           */
        /*----------------------------------------------------------*/

        /* direct sample rate */
        case 7: {
            if (!enquire) {
                xbvars.directhz = (uint16_t)args->data;
            }
            return (int32_t)xb_getrate();
        }

        /* 8bit sample format */
        case 8: {/* 8bit */
            if (!enquire && ((args->data == XB_FMT_SIGNED) || (args->data == XB_FMT_UNSIGNED))) {
                xbvars.fmt[0] = (int8_t)args->data;
            }
            return xbvars.fmt[0];
        }

        /* 16bit sample format */
        case 9: {
            if (!enquire && ((args->data == (XB_FMT_SIGNED | XB_FMT_BIGENDIAN)) ||
                             (args->data == (XB_FMT_UNSIGNED | XB_FMT_BIGENDIAN)) ||
                             (args->data == (XB_FMT_SIGNED | XB_FMT_LITTLEENDIAN)) ||
                             (args->data == (XB_FMT_UNSIGNED | XB_FMT_LITTLEENDIAN)))) {
                xbvars.fmt[1] = (int8_t)args->data;
            }
            return xbvars.fmt[1];
        }

        /* 24bit sample format */
        case 10: {
            return 0;
        }

        /* 32bit sample format */
        case 11: {
            return 0;
        }

        /* mixer controls */
        case 12: case 13:   /* master   */
        case 14: case 15:   /* mic      */
        case 16: case 17:   /* fm       */
        case 18: case 19:   /* line     */
        case 20: case 21:   /* cd       */
        case 22: case 23:   /* tv       */
        case 24: case 25: { /* aux      */
            static const uint16_t map[] = {
                SYSMIXER_ID_MASTER,
                SYSMIXER_ID_MIC,
                SYSMIXER_ID_FM,
                SYSMIXER_ID_LINE,
                SYSMIXER_ID_CD,
                SYSMIXER_ID_TV,
                SYSMIXER_ID_AUX
            };
            uint16_t id = map[(args->mode - 12) >> 1];
            uint8_t val = (args->data <= 0) ? 0 : (args->data >= 255) ? 255 : args->data;
        #if SNDCMD_IS_ATTENUATION
            if (!enquire) {
                mixer_SetValueById(id, 255 - val);
            }
            return 255 - mixer_GetValueById(id);
        #else
            if (!enquire) {
                mixer_SetValueById(id, val);
            }
            return mixer_GetValueById(id);
        #endif            
        }
    }
    return 0L;
}

/*------------------------------------------------------------------------------*/
/* $83 : setbuffer                                                              */
/*------------------------------------------------------------------------------*/
typedef struct {int16_t reg; void* begaddr; void* endaddr;} xb_setbuffer_args;
int32_t xb_setbuffer(xb_setbuffer_args* args) {
    dprintf(("xb_setbuffer %04x %08lx %08lx\n", args->reg, args->begaddr, args->endaddr));

    if (args->reg == SR_PLAY) {
        if (args->endaddr <= args->begaddr) {
            return XB_BADARGS;
        }
        xbvars.playbeg = args->begaddr;
        xbvars.playend = args->endaddr;
        if (xbvars.bufoper & SB_PLA_ENA) {
            pcm_SetBuffer(xbvars.playbeg, xbvars.playend);
        }
    }
    return XB_OK;
}

/*------------------------------------------------------------------------------*/
/* $84 : setmode                                                                */
/*------------------------------------------------------------------------------*/
typedef struct {int16_t mode; } xb_setmode_args;
int32_t xb_setmode(xb_setmode_args* args) {
    dprintf(("xb_setmode %04x\n", args->mode));
    if (args->mode < 0) {
        return xbvars.mode;
    }
    if (((args->mode & 0xff) > XB_MODE_MAX_PLAY) || ((args->mode >> 8) > XB_MODE_MAX_REC)) {
        return 1L;
    }
    xbvars.mode = args->mode;
    return XB_OK;
}

/*------------------------------------------------------------------------------*/
/* $85 : settracks                                                              */
/* Set number of record and playback tracks                                     */
/*                                                                              */
/* The XBIOS routine settracks sets the number of the recording (rectracks)     */
/* and playback tracks (playtracks). A maximum of 4 stereo tracks is            */
/* available at a time. The value -1 is passed as the argument!                 */
/*------------------------------------------------------------------------------*/
typedef struct {int16_t playtracks; int16_t rectracks; } xb_settracks_args;
int32_t xb_settracks(xb_settracks_args* args) {
    (void)args;
    dprintf(("xb_settracks %04x %04x\n", args->playtracks, args->rectracks));
    return XB_OK;   /* always success */
}

/*------------------------------------------------------------------------------*/
/* $86 : setmontracks                                                           */
/* Set playback track for internal loudspeaker                                  */
/*                                                                              */
/* The XBIOS routine setmontracks specifies which track should be output via    */
/* the internal loudspeaker. This can only play back one track at a time.       */
/* montrack determines one of the four available tracks to monitor,             */
/* which are numbered from 0 to 3.                                              */
/*------------------------------------------------------------------------------*/
typedef struct {int16_t montrack; } xb_setmontracks_args;
int32_t xb_setmontracks(xb_setmontracks_args* args) {
    (void)args;
    dprintf(("xb_setmontracks %04x %04x\n", args->montrack));
    return XB_OK;   /* always success */
}

/*------------------------------------------------------------------------------*/
/* $87 : setinterrupt                                                           */
/* src_iter = 2 is gsxb special extension to install gsxb_addr as int handler   */
/*  this func should return with rts. called with D0 filled with info           */
/*  see GSXB documentation at: https://assemsoft.atari.org/gsxb/gsxbios.txt     */
/*------------------------------------------------------------------------------*/
typedef struct {int16_t src_inter; int16_t cause; uint32_t gsxb_addr; } xb_setinterrupt_args;
int32_t xb_setinterrupt(xb_setinterrupt_args* args) {
    dprintf(("xb_setinterrupt %04x %04x\n", args->src_inter, args->cause));
    /*
    src_inter
      0 = TimerA
      1 = MFP Int7
      2 = GSXB callback (addr parameter)
    */

    if ((args->src_inter < 0) || (args->src_inter > 2)) {
        return XB_BADR;
    }

    /* cause: bit 0 = play, bit 1 = record. there is no recording */
    if (args->cause & XB_CAUSE_PLAY) {
        xbvars.intaddr = args->gsxb_addr;
        switch (args->src_inter) {
            case 0: {
                xbvars.intbits = 0x4;
                xb_timera_count = 0;
                if (xb_useShadowTimerA()) {
                    dprintf((" timera_shadow\n"));
                    if (!xb_timera_block) {
                        xb_timera_enab  = *((volatile uint8_t*)0xfffa07UL);
                        xb_timera_enab |= *((volatile uint8_t*)0xfffa13UL);
                        xb_timera_enab &= (1 << 5);
                        xb_timera_ctrl = *((volatile uint8_t*)0xfffa19UL);
                        xb_timera_data = *((volatile uint8_t*)0xfffa1fUL);
                    }
                    pcm_SetCallback(xb_trigger_timera_shadow);
                } else {
                    dprintf((" timera\n"));
                    pcm_SetCallback(xb_trigger_timera);
                }
            } break;
            case 1: {
                xbvars.intbits = 0x1;
                dprintf((" mfp7\n"));
                pcm_SetCallback(xb_trigger_mfp7);
            } break;
            case 2: {
                xbvars.intbits = 0x0;
                dprintf((" gsxb\n"));
                pcm_SetCallback(xb_trigger_gsxb);
            } break;
        }
    } else {
        xbvars.intbits = 0;
        dprintf((" off"));
        pcm_SetCallback(0);
    }
    return XB_OK;
}

/*------------------------------------------------------------------------------*/
/* $88 : buffoper                                                               */
/* bit 0    playback enable                                                     */
/* bit 1    playback repeat                                                     */
/* bit 2    record enable                                                       */
/* bit 3    record repeat                                                       */
/*------------------------------------------------------------------------------*/
typedef struct {int16_t mode; } xb_buffoper_args;
int32_t xb_buffoper(xb_buffoper_args* args) {

#if XBDEBUG
    if (args->mode != -1) {
        dprintf(("xb_buffoper %04x\n", args->mode));
    }
#endif    

    if (args->mode < 0) {
        if ((xbvars.bufoper & SB_PLA_ENA) && !pcm_IsPlaying()) {
            xbvars.bufoper &= ~SB_PLA_ENA;
        }
        return xbvars.bufoper;
    }

    /* no recording, only the playback bits are kept */
    xbvars.bufoper = (uint8_t)(args->mode & (SB_PLA_ENA | SB_PLA_RPT));
    if (args->mode & SB_PLA_ENA) {
        bool loop = (args->mode & SB_PLA_RPT) ? true : false;
        if (pcm_IsPlaying()) {
            pcm_SetLoop(loop);
        } else {
            xb_timera_block = xb_useShadowTimerA() ? 1 : 0;
            pcm_Play(xb_getformat(), xb_getrate(), xbvars.playbeg, xbvars.playend, loop);
        }
    } else {
        pcm_Stop();
        xb_timera_block = 0;
    }

    return XB_OK;
}

/*------------------------------------------------------------------------------*/
/* $89 : dsptristate                                                            */
/*                                                                              */
/* uncouples connections from the multiplexer connection matrix when            */
/* external hardware is connected to the SSI port of the DSP.                   */
/*                                                                              */
/* dspxmit. 0 = disconnect, 1 = connect                                         */
/* dsprec.  0 = disconnect, 1 = connect                                         */
/*------------------------------------------------------------------------------*/
typedef struct {int16_t dspxmit; int16_t dsprec; } xb_dsptristate_args;
int32_t xb_dsptristate(xb_dsptristate_args* args) {
    (void)args;
    dprintf(("xb_dsptristate %04x\n", args->dspxmit, args->dsprec));
    return XB_OK;   /* always success */
}

/*------------------------------------------------------------------------------*/
/* $8A : gpio                                                                   */
/*                                                                              */
/* The XBIOS routine gpio serves for communication via the general purpose      */
/* pins of the external DSP connector.                                          */
/*                                                                              */
/* mode 0: Setting the input/output direction.                                  */
/*  The lower three bits of data represent the general purpose pins.            */
/*  A set bit represents an output pin and a cleared bit an input pin.          */
/*                                                                              */
/* mode 1: Read the three general purpose pins.                                 */
/*  Their state will be returned in the lower three bits of the                 */
/*  returned value. data is ignored.                                            */
/*                                                                              */
/* mode 2: Write the lower three bits of data to the corresponding              */
/*  general purpose pins. Afterwards the parameter data holds the new state     */
/*  of the general purpose pins.                                                */
/*------------------------------------------------------------------------------*/
typedef struct {int16_t mode; int16_t data; } xb_gpio_args;
int32_t xb_gpio(xb_gpio_args* args) {
    /* this is sometimes used to detect the presence of an external */
    /* clock on Falcon, used for standard pc sound frequencies      */
    int32_t ret = XB_OK;
    dprintf(("xb_gpio %04x\n", args->mode, args->data));
    switch (args->mode) {
        case GPIO_SET: {
            /* gpio direction, lower three bits, 1 = out */
            xbvars.gpiodir = (0x0007 & ((uint16_t)args->data));
            break;
        }

        case GPIO_READ: {
            /* read gpio lower three bits */
#if XB_FAKE_EXTCLK
            ret = 0x0002L | (xbvars.gpiodta & 0x01);
#else
            ret = (uint32_t)(0x0007 & (xbvars.gpiodir & xbvars.gpiodta));
#endif
            break;
        }

        case GPIO_WRITE: {
            xbvars.gpiodta = (0x0007 & args->data);
            break;
        }
    }
    return ret;
}

/*------------------------------------------------------------------------------*/
/* $8B : devconnect                                                             */
/*------------------------------------------------------------------------------*/
typedef struct {int16_t src; int16_t dst; int16_t srcclk; int16_t prescale; int16_t protcol; } xb_devconnect_args;
int32_t xb_devconnect(xb_devconnect_args* args) {
    dprintf(("xb_devconnect %04x\n", args->src, args->dst, args->srcclk, args->prescale, args->protcol));

    /* return value of Devconnect is broken on Falcon TOS */

    if ((args->srcclk < CLK25M) || (args->srcclk > CLK32M) ||
        (args->prescale < 0) || (args->prescale > 11)) {
        return 1L;
    }

    if ((args->src == DMAPLAY) && (args->dst & (DAC | EXTOUT))) {
        xbvars.clk = (uint8_t)args->srcclk;
        xbvars.prescale = (uint8_t)args->prescale;
        if (args->prescale != 0) {
            xbvars.directhz = 0;
        }
    }
    return XB_OK;
}

/*------------------------------------------------------------------------------*/
/* $8C : sndstatus                                                              */
/*------------------------------------------------------------------------------*/
typedef struct {int16_t reset; } xb_sndstatus_args;
int32_t xb_sndstatus(xb_sndstatus_args* args) {
    dprintf(("xb_sndstatus %04x\n", args->reset));
    switch (args->reset) {

        /*----------------------------------------------------------*/
        /* Falcon                                                   */
        /*----------------------------------------------------------*/

        /* inquire dac+adc error status */
        case SND_CHECK: {
            return SS_OK;
        }

        /* reset soundsystem */
        case SND_RESET: {
            /*
            - Gain and attentuation are zeroed
            - Old matrix connections are reset
            - ADDERIN is disabled
            - Mode is set to 8-Bit Stereo
            - Play and record tracks are set to 0
            - Monitor track is set to 0
            - Interrupts are disabled
            - Buffer operation is disabled
            */
            pcm_SetCallback(0);
            pcm_Stop();
            xb_reset();
            return XB_OK;
        }

        /*----------------------------------------------------------*/
        /* MilanBlaster / GSXB extensions                           */
        /*----------------------------------------------------------*/

        /* inquire bit-depth */
        case 2: {
            return
                (1 << 0) |  /*  8bit, supported */
                (1 << 1) |  /* 16bit, supported */
                (0 << 2) |  /* 24bit, not supported */
                (0 << 3);   /* 32bit, not supported */
        }
        /* inquire available inputs */
        case 3: {
            /* todo: we should ask the mixer about this... */
            return
                (0 << 0) |  /* adc      */
                (1 << 1) |  /* dac      */
                (1 << 2) |  /* mic      */
                (1 << 3) |  /* fm       */
                (1 << 4) |  /* line     */
                (1 << 5) |  /* cd       */
                (1 << 6) |  /* tv       */
                (1 << 7);   /* aux      */
        }

        /* inquire available inputs for ADC */
        case 4: {
            return 0;       /* no recording support yet */
        }

        /* inquire duplex operation */
        case 5: {
            return 0;       /* half duplex */
        }

        /* inquire 8bit sample format */
        case 8: {
            return XB_FMT_SUPPORT_8BIT;
        }

        /* inquire 16bit sample format */
        case 9: {
            return XB_FMT_SUPPORT_16BIT;
        }
        
        /* inquire 24 bit sample format */
        case 10: {
            return 0;
        }

        /* inquire 32 bit sample format */
        case 11: {
            return 0;
        }

        /* to quote gsxb... 'who the hell invented these incredibly stupid 0x89xx modes?! */

        /* Inquire value of Falcon030 registers 0xff8900 and 0xff8901 */
        case 0x8900: {
            /*
              %0000 xxxx 00xx 00xx
                    ||||   ||   ||
                    ||||   ||   ||>Playback enable
                    ||||   ||   |>Playback repeat
                    ||||   ||>Record enable
                    ||||   |>Record repeat
                    ||||>MFP-15 Int. at Playback end
                    |||>MFP-15 Int. at Record end
                    ||>Timer A Int. at Playback end
                    |>Timer A Int. at Record end
                    */
            xb_buffoper_args bo;
            bo.mode = -1;
            return (xb_buffoper(&bo) & (SB_PLA_ENA | SB_PLA_RPT)) | ((int32_t)xbvars.intbits << 8);
        }

        /* Inquire value of Falcon030 registers 0xff8902, 0xff8904 and 0xff8906 */
        case 0x8902: {
            /* ret = Frame Base Address */
            return (int32_t)xbvars.playbeg;
        }

        /* Inquire value of Falcon030 registers 0xff890e, 0xff8910 and 0xff8912 */
        case 0x890e: {
            /* ret = Frame End Address */
            return (int32_t)xbvars.playend;
        }

        /* Inquire value of Falcon030 registers 0xff8920 and 0xff8921 */
        case 0x8920: {
            /*
             %00xx 00xx xx00 00xx
                ||   || ||     ||
                ||   || ||     ||>00 = 6258 Hz
                ||   || ||     ||>01 = 12517 Hz
                ||   || ||     ||>10 = 25033 Hz
                ||   || ||     ||>11 = 50066 Hz
                ||   || ||>00 = 8-bit stereo
                ||   || ||>01 = 16-bit stereo
                ||   || ||>10 = 8-bit mono
                ||   || ||>11 = 16-bit mono
                ||   ||>Play tracks
                ||>Monitor track
                */
            return (int32_t)(((uint16_t)xbvars.mode << 6) | xbvars.prescale_ste);
        }

    }
    return XB_NODEV;
}

/*------------------------------------------------------------------------------*/
/* $8D : buffptr                                                                */
/*  returns the current position of the playback and capture pointers.          */
/*  PTR is a pointer to a structure that is filled in with the                  */
/*      current position of the Playback (DAC) and capture (ADC) pointers       */
/*------------------------------------------------------------------------------*/
typedef struct {void* playback_pos; void* capture_pos; int32_t reserved1; int32_t reserved2; } xb_buffptr_ptrs;
typedef struct {xb_buffptr_ptrs* ptr; } xb_buffptr_args;
int32_t xb_buffptr(xb_buffptr_args* args) {
    /*dprintf(("xb_buffptr %08lx\n", (uint32_t)args->ptr));*/
    if (args->ptr) {
        if (pcm_IsPlaying()) {
            uint32_t end;
            uint32_t pos = (uint32_t)pcm_GetPos(0, (void**)&end) + XB_BUFFPTR_LOOKAHEAD;
            args->ptr->playback_pos = (void*)((pos > end) ? end : pos);
        } else {
            args->ptr->playback_pos = xbvars.playbeg;
        }
        args->ptr->capture_pos = (void*)0;
    }
    return XB_OK;
}

/*
 * CPU abstraction layer
 */

#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include "cpu.h"
#include "xbios.h"
#include "bios.h"
#include "gemdos.h"

#include <time.h>

static uint8_t ram[1024*1024*16];
static uint32_t pd;

/* Below the tinyalloc heap at 0x8000 */
#define SYS_PD_ADDR     0x00007000
#define PTERM0_ADDR     0x00006f00
#define PRIVV_ADDR      0x00006e00
#define SYS_STACK_TOP   0x00006e00
#if defined(_MSC_VER) || defined(WIN32)
#include <windows.h>
LARGE_INTEGER performancecounter_frequency;
#endif

uint32_t cpu_init(int argc, char **argv, char **envp)
{
    pd = SYS_PD_ADDR; /* System basepage */

    m68k_init();
    m68k_set_cpu_type(M68K_CPU_TYPE_68030);
    m68k_pulse_reset();

    xbios_init(ram, sizeof(ram));
    bios_init(ram, sizeof(ram));
    gemdos_init(ram, sizeof(ram));

    /* Programs that end with rts (Alcyon cp68, ...) return to Pterm0() */
    WRITE_WORD(ram, PTERM0_ADDR + 0, 0x4267);   /* clr.w -(sp) */
    WRITE_WORD(ram, PTERM0_ADDR + 2, 0x4e41);   /* trap #1     */

    /* Same as TOS, user mode "move sr,<ea>" is patched to "move ccr,<ea>" and retried */
    {
        static const uint16_t priv[] = {
            0x2f00,                 /*     move.l  d0,-(sp)        */
            0x2f08,                 /*     move.l  a0,-(sp)        */
            0x206f, 0x000a,         /*     movea.l 10(sp),a0       */
            0x3010,                 /*     move.w  (a0),d0         */
            0x0240, 0xffc0,         /*     andi.w  #$ffc0,d0       */
            0x0c40, 0x40c0,         /*     cmpi.w  #$40c0,d0       */
            0x660a,                 /*     bne.s   fail            */
            0x08d0, 0x0001,         /*     bset    #1,(a0)         */
            0x205f,                 /*     movea.l (sp)+,a0        */
            0x201f,                 /*     move.l  (sp)+,d0        */
            0x4e73,                 /*     rte                     */
            0x3f3c, 0xffff,         /* fail: move.w #-1,-(sp)      */
            0x3f3c, 0x004c,         /*     move.w  #$4c,-(sp)      */
            0x4e41,                 /*     trap    #1  (Pterm)     */
        };
        for (int i = 0; i < sizeof(priv) / sizeof(priv[0]); i++)
        {
            WRITE_WORD(ram, PRIVV_ADDR + 2 * i, priv[i]);
        }
        WRITE_LONG(ram, 8 * 4, PRIVV_ADDR);
    }

#if defined(_MSC_VER) || defined(WIN32)
    QueryPerformanceFrequency(&performancecounter_frequency);
#endif

    uint32_t p_lowtpa  = pd;                    /* Start address of the TPA            */
    uint32_t p_hitpa   = p_lowtpa + 256;        /* First byte after the end of the TPA */
    uint32_t p_tbase   = 0;                     /* Start address of the program code   */
    uint32_t p_tlen    = 0;                     /* Length of the program code          */
    uint32_t p_dbase   = 0;                     /* Start address of the DATA segment   */
    uint32_t p_dlen    = 0;                     /* Length of the DATA section          */
    uint32_t p_bbase   = 0;                     /* Start address of the BSS segment    */
    uint32_t p_blen    = 0;                     /* Length of the BSS section           */
    uint32_t p_dta     = p_lowtpa + 128;        /* Pointer to the default DTA          */
                                                /* Warning: Points first to the        */
                                                /* command line !                      */
    uint32_t p_parent  = 0;                     /* Pointer to the basepage of the      */
                                                /* calling processes                   */
    uint32_t p_resrvd0 = 0;                     /* Reserved                            */
    uint32_t p_env     = p_hitpa;               /* Address of the environment string   */

    strcpy((char*)&ram[p_hitpa], "PATH="); p_hitpa += 6;
    strcpy((char*)&ram[p_hitpa], "."); p_hitpa += 2;
    ram[p_hitpa++] = 0;
    ram[p_hitpa++] = 0;

    memset(&ram[pd + OFF_P_CMDLIN], 0, 128);

    WRITE_LONG(ram, pd + OFF_P_LOWTPA,  p_lowtpa);
    WRITE_LONG(ram, pd + OFF_P_HITPA,   p_hitpa);
    WRITE_LONG(ram, pd + OFF_P_TBASE,   p_tbase);
    WRITE_LONG(ram, pd + OFF_P_TLEN,    p_tlen);
    WRITE_LONG(ram, pd + OFF_P_DBASE,   p_dbase);
    WRITE_LONG(ram, pd + OFF_P_DLEN,    p_dlen);
    WRITE_LONG(ram, pd + OFF_P_BBASE,   p_bbase);
    WRITE_LONG(ram, pd + OFF_P_BLEN,    p_blen);
    WRITE_LONG(ram, pd + OFF_P_DTA,     p_dta);
    WRITE_LONG(ram, pd + OFF_P_PARENT,  p_parent);
    WRITE_LONG(ram, pd + OFF_P_RESRVD0, p_resrvd0);
    WRITE_LONG(ram, pd + OFF_P_ENV,     p_env);

    return pd;
}

/* Parent context while a Pexec'd child runs */
static struct
{
    uint32_t regs[M68K_REG_SR + 1];
    uint32_t pd;
} contexts[16];
static int ncontexts;

/* Length of an environment up to its double NUL or, with stop_at_argv, up to an ARGV= entry */
static uint32_t env_length(uint32_t env, bool stop_at_argv)
{
    uint32_t p = env;

    while(ram[p] && !(stop_at_argv && !strncmp((char*)&ram[p], "ARGV=", 5)))
    {
        p += strlen((char*)&ram[p]) + 1;
    }
    return p - env;
}

/*
 * Load a program as a child of parent_pd. The environment is copied from env_src
 * (up to env_len bytes, without the terminating NUL); with use_argv, an ARGV
 * entry is appended with the command line. A tpasize of 0 takes the biggest free block.
 */
static bool load(uint8_t* bin, uint32_t tpasize, const char * p_cmdlin, uint32_t parent_pd,
                 uint32_t env_src, uint32_t env_len, bool use_argv)
{
    uint32_t env_size = env_len + (use_argv && p_cmdlin ? strlen(p_cmdlin) + 20 : 0) + 2;
    uint32_t p_env    = Malloc(env_size);     /* Address of the environment string   */
    uint32_t new_pd;

    if(!tpasize)
    {
        tpasize = Malloc(-1) & ~1;
    }
    new_pd = Malloc(tpasize);

    if(!new_pd || !p_env || READ_WORD(bin, 0) != 0x601a ||
       256 + READ_LONG(bin, 2) + READ_LONG(bin, 6) + READ_LONG(bin, 10) > tpasize)
    {
        if(new_pd)
        {
            Mfree(new_pd);
        }
        if(p_env)
        {
            Mfree(p_env);
        }
        return false;
    }
    pd = new_pd;

    uint16_t ph_branch      = READ_WORD(bin,  0);   /* Branch to start of the program  */
                                                    /* (must be 0x601a!)               */
    uint32_t ph_tlen        = READ_LONG(bin,  2);   /* Length of the TEXT segment      */
    uint32_t ph_dlen        = READ_LONG(bin,  6);   /* Length of the DATA segment      */
    uint32_t ph_blen        = READ_LONG(bin, 10);   /* Length of the BSS segment       */
    uint32_t ph_slen        = READ_LONG(bin, 14);   /* Length of the symbol table      */
    uint32_t ph_res1        = READ_LONG(bin, 18);   /* Reserved, should be 0;          */
                                                    /* Required by PureC               */
    uint32_t ph_prgflags    = READ_LONG(bin, 22);   /* Program flags                   */
    uint16_t ph_absflag     = READ_WORD(bin, 26);   /* 0 = Relocation info present     */

    (void)ph_res1;

 /*   printf("ph_branch    = %08x\n", ph_branch);
    printf("ph_tlen      = %08x\n", ph_tlen);
    printf("ph_dlen      = %08x\n", ph_dlen);
    printf("ph_blen      = %08x\n", ph_blen);
    printf("ph_slen      = %08x\n", ph_slen);
    printf("ph_res1      = %08x\n", ph_res1);
    printf("ph_prgflags  = %08x\n", ph_prgflags);
    printf("ph_absflag   = %08x\n", ph_absflag); */

    (void)ph_branch;

    uint32_t p_lowtpa  = pd;                    /* Start address of the TPA            */
    uint32_t p_hitpa   = p_lowtpa + tpasize;    /* First byte after the end of the TPA */
    uint32_t p_tbase   = p_lowtpa + 256;        /* Start address of the program code   */
    uint32_t p_tlen    = ph_tlen;               /* Length of the program code          */
    uint32_t p_dbase   = p_tbase + p_tlen;      /* Start address of the DATA segment   */
    uint32_t p_dlen    = ph_dlen;               /* Length of the DATA section          */
    uint32_t p_bbase   = p_dbase + p_dlen;      /* Start address of the BSS segment    */
    uint32_t p_blen    = ph_blen;               /* Length of the BSS section           */
    uint32_t p_dta     = p_lowtpa + 128;        /* Pointer to the default DTA          */
                                                /* Warning: Points first to the        */
                                                /* command line !                      */
    uint32_t p_parent  = parent_pd;             /* Pointer to the basepage of the      */
                                                /* calling processes                   */
    uint32_t p_resrvd0 = 0;                     /* Reserved                            */

    WRITE_LONG(ram, pd + OFF_P_LOWTPA,  p_lowtpa);
    WRITE_LONG(ram, pd + OFF_P_HITPA,   p_hitpa);
    WRITE_LONG(ram, pd + OFF_P_TBASE,   p_tbase);
    WRITE_LONG(ram, pd + OFF_P_TLEN,    p_tlen);
    WRITE_LONG(ram, pd + OFF_P_DBASE,   p_dbase);
    WRITE_LONG(ram, pd + OFF_P_DLEN,    p_dlen);
    WRITE_LONG(ram, pd + OFF_P_BBASE,   p_bbase);
    WRITE_LONG(ram, pd + OFF_P_BLEN,    p_blen);
    WRITE_LONG(ram, pd + OFF_P_DTA,     p_dta);
    WRITE_LONG(ram, pd + OFF_P_PARENT,  p_parent);
    WRITE_LONG(ram, pd + OFF_P_RESRVD0, p_resrvd0);
    WRITE_LONG(ram, pd + OFF_P_ENV,     p_env);

    memset(&ram[pd + OFF_P_RESRVD1 ], 0, 80);
    memset(&ram[pd + OFF_P_CMDLIN], 0, 128);
    ram[pd + OFF_P_CMDLIN+0] = 127;

    char* env = (char*)&ram[p_env];
    memmove(env, &ram[env_src], env_len);
    env += env_len;

    if (p_cmdlin)
    {
        if (use_argv)
        {
            strcpy(env, "ARGV="); env += 6;
            strcpy(env, "binary.prg"); env += 11;   // todo: real application name
            const char* pin = p_cmdlin;
            while (*pin)
            {
                char c = *pin++;
                *env++ = (c == ' ') ? 0 : c;
            }
            *env++ = 0;
        }

        int l_cmdlin = strlen(p_cmdlin);
        if (l_cmdlin < 126)
        {
            ram[pd + OFF_P_CMDLIN] = l_cmdlin;
            strcpy((char*)&ram[pd + OFF_P_CMDLIN + 1], p_cmdlin);
        }
    }
    *env++ = 0;
    *env++ = 0;


#if 0
    env = (char*)&ram[p_env];
    while (*env)
    {
        char* s = env;
        int   l = env ? strlen(env) : 0;
        if (s) {
            printf("env = [%s]\n", env);
        }
        env += (l + 1);
    }
#endif
    



    memcpy(&ram[p_tbase], bin + 28, p_tlen + p_dlen);

    /* As GEMDOS: clear the BSS, or the rest of the TPA unless fastload is set */
    memset(&ram[p_bbase], 0, (ph_prgflags & 1) ? p_blen : p_hitpa - p_bbase);

 /*   printf("p_lowtpa = %08x\n", p_lowtpa);
    printf("p_hitpa  = %08x\n", p_hitpa);
    printf("p_tbase  = %08x\n", p_tbase);
    printf("p_tlen   = %08x\n", p_tlen);
    printf("p_dbase  = %08x\n", p_dbase);
    printf("p_dlen   = %08x\n", p_dlen);
    printf("p_bbase  = %08x\n", p_bbase);
    printf("p_blen   = %08x\n", p_blen);
    printf("p_dta    = %08x\n", p_dta);
    printf("p_parent = %08x\n", p_parent);
    printf("p_resrvd0= %08x\n", p_resrvd0);
    printf("p_env    = %08x\n", p_env);*/
  
    if(!ph_absflag)
    {
        uint32_t fix = p_tbase;
        uint8_t* rel = bin + 28 + ph_tlen + ph_dlen + ph_slen;

        uint32_t off = READ_LONG(rel, 0);

        if(off)
        {
            fix += off;

        //    printf("Relocating... (%08x = %08x + %08x)\r\n", fix, READ_LONG(ram, fix), p_tbase);
            WRITE_LONG(ram, fix, READ_LONG(ram, fix) + p_tbase);
 
            rel += 4;

            while(*rel)
            {
                if(*rel == 1)
                {
                    fix += 254;
                }
                else
                {

                    fix += *rel;

              //      printf("Relocating... (%08x = %08x + %08x)\r\n", fix, READ_LONG(ram, fix), p_tbase);
                    WRITE_LONG(ram, fix, READ_LONG(ram, fix) + p_tbase);
                }

                rel++;
            }
        }

    }

    /* Launch binary */
    m68k_set_reg(M68K_REG_SP, p_hitpa - 8);
    WRITE_LONG(ram, p_hitpa - 8, PTERM0_ADDR);
    WRITE_LONG(ram, p_hitpa - 4, pd);
    m68k_set_reg(M68K_REG_PC, p_tbase);
    m68k_set_reg(M68K_REG_A0, 0); /* launch as non-accessory */

    return true;
}

bool cpu_load(uint8_t* bin, uint32_t tpasize, const char * p_cmdlin, uint32_t parent_pd)
{
    uint32_t env = READ_LONG(ram, parent_pd + OFF_P_ENV);

    return load(bin, tpasize, p_cmdlin, parent_pd, env, env_length(env, false), true);
}

/* Pexec mode 0: start a child of the current process, resumed by cpu_term() */
bool cpu_exec(uint8_t* bin, uint32_t cmd, uint32_t env)
{
    uint32_t env_len;
    int i;

    if(ncontexts == sizeof(contexts) / sizeof(contexts[0]))
    {
        return false;
    }

    for(i = M68K_REG_D0; i <= M68K_REG_SR; i++)
    {
        contexts[ncontexts].regs[i] = m68k_get_reg(NULL, i);
    }
    contexts[ncontexts].pd = pd;

    /* An inherited environment loses the parent's ARGV */
    if(env)
    {
        env_len = env_length(env, false);
    }
    else
    {
        env = READ_LONG(ram, pd + OFF_P_ENV);
        env_len = env_length(env, true);
    }

    if(!load(bin, 0, NULL, pd, env, env_len, false))
    {
        return false;
    }

    /* As GEMDOS: up to the first NUL, length byte included and kept as given (127 = ARGV) */
    for(i = 0; i < 0x7d && ram[cmd + i]; i++)
    {
        ram[pd + OFF_P_CMDLIN + i] = ram[cmd + i];
    }
    ram[pd + OFF_P_CMDLIN + i] = 0;

    ncontexts++;
    return true;
}

/* Pterm: resume the parent with the exit code, or leave if this is the first program */
int32_t cpu_term(int16_t status)
{
    uint32_t child = pd;
    int i;

    if(!ncontexts)
    {
        exit(status);
    }

    gemdos_pterm(child);
    Mfree(READ_LONG(ram, child + OFF_P_ENV));
    Mfree(child);

    ncontexts--;
    m68k_set_reg(M68K_REG_SR, contexts[ncontexts].regs[M68K_REG_SR]);
    for(i = M68K_REG_D0; i <= M68K_REG_PC; i++)
    {
        m68k_set_reg(i, contexts[ncontexts].regs[i]);
    }
    pd = contexts[ncontexts].pd;

    return status;
}


unsigned int cpu_read_byte(unsigned int address)
{
    if(address > sizeof(ram))
    {
        return 0;
    }

    return READ_BYTE(ram, address);
}

unsigned int cpu_read_word(unsigned int address)
{
    if(address > sizeof(ram))
    {
        return 0;
    }

    return READ_WORD(ram, address);
}

unsigned int cpu_read_long(unsigned int address)
{
    if(address > sizeof(ram))
    {
        return 0;
    }

    switch(address)
    {
        case 0x4ba:
        {
#if defined(_MSC_VER) || defined(WIN32)
            LARGE_INTEGER t;
            QueryPerformanceCounter(&t);
            uint32_t ticks200 = (uint32_t)(((double)t.QuadPart / (double)performancecounter_frequency.QuadPart)*200.0);
            WRITE_LONG(ram, address, ticks200);
#else
            struct timespec ts;
            clock_gettime(CLOCK_MONOTONIC_RAW, &ts);

            uint32_t ticks200 = (ts.tv_nsec / (1000000000/200)) + ts.tv_sec * 200;

            WRITE_LONG(ram, address, ticks200);
#endif
        }
            break;

        default:
        {

        }
            break;
    }

    return READ_LONG(ram, address);
}

unsigned int cpu_read_word_dasm(unsigned int address)
{
    if(address > sizeof(ram))
    {
        return 0;
    }

    return READ_WORD(ram, address);
}

unsigned int cpu_read_long_dasm(unsigned int address)
{
    if(address > sizeof(ram))
    {
        return 0;
    }

    return READ_LONG(ram, address);
}

void cpu_write_byte(unsigned int address, unsigned int value)
{
    if(address > sizeof(ram))
    {
        return;
    }

    WRITE_BYTE(ram, address, value);
}

void cpu_write_word(unsigned int address, unsigned int value)
{
    if(address > sizeof(ram))
    {
        return;
    }

    WRITE_WORD(ram, address, value);
}

void cpu_write_long(unsigned int address, unsigned int value)
{
    if(address > sizeof(ram))
    {
        return;
    }

    WRITE_LONG(ram, address, value);
}

char* m68ki_disassemble_quick(unsigned int pc, unsigned int cpu_type);
void cpu_callback_instruction(void)
{
}

void cpu_callback_pc_changed(uint32_t pc)
{
    
}

void cpu_callback_trap(uint32_t vector)
{
    /* exceptions on the system stack */
    if(!(m68k_get_reg(NULL, M68K_REG_SR) & 0x2000))
    {
        m68k_set_reg(M68K_REG_ISP, SYS_STACK_TOP);
    }

    switch(vector)
    {
        case 0x10:  /* LINEA */
        {
            printf("IGNORING LineaA\n");
        }
            break;

        case 0x21:  /* GEMDOS */
        {
            uint16_t opcode = READ_WORD(ram, m68k_get_reg(NULL, M68K_REG_SP));

            m68k_set_reg(M68K_REG_D0, gemdos_dispatch(opcode, pd));
        }
            break;

        case 0x22:
        {
            /* d0.w == 0 is the old CP/M terminate (Alcyon tools exit this way) */
            if ((m68k_get_reg(NULL, M68K_REG_D0) & 0xffff) == 0)
            {
                m68k_set_reg(M68K_REG_D0, gemdos_dispatch(0x0000, pd));
                break;
            }
            printf("Ignoring AES/VDI call\n");
        }
            break;

        case 0x2d: /* BIOS */
        {
            uint16_t opcode = READ_WORD(ram, m68k_get_reg(NULL, M68K_REG_SP));

            m68k_set_reg(M68K_REG_D0, bios_dispatch(opcode,pd));
        }
          break;


        case 0x2e:  /* XBIOS */
        {
            uint16_t opcode = READ_WORD(ram, m68k_get_reg(NULL, M68K_REG_SP));

            m68k_set_reg(M68K_REG_D0, xbios_dispatch(opcode,pd));
        }
          break;

        default:
        {
            fprintf(stderr, "trap not implemented (vec %08x)\n", vector);
            exit(1);
        }
            break;
    }
}

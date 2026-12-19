#include "sys.h"
#include "lib.h"
#include "hw/cpu.h"
#include "hw/uart.h"
#include "hw/rtc.h"
#include "hw/ikbd.h"
#include "hw/vga.h"
#include "hw/flash.h"
#include "hw/pram.h"
#include "monitor.h"
#include "config.h"
#include "m68k_disasm.h"

// todo:
//  - add/remove modules (name, start, len)
//      - support symbols
//  - add/remove breakpoints
//      - rom breakpoints require copy to ram and mmumap
//  - callstack record with T0 trace (option, default off)
//  - singlestep using T1 trace
//


#define MONBUFFERSIZE 1024
char monBuffer[MONBUFFERSIZE] __attribute__((aligned(4)));

uint32_t dump_old_addr __attribute__((aligned(4)));
uint32_t dump_old_size __attribute__((aligned(4)));
uint32_t dasm_old_addr __attribute__((aligned(4)));
uint32_t dasm_old_size __attribute__((aligned(4)));
regs_t*  cpuregs __attribute__((aligned(4)));

static uint32_t* getRegPtr(regs_t* regs, char* name) {
    static const char* regnames[] = {
        "buscr","itt1","itt0","dtt1","dtt0",
        "tc","srp","urp","cacr",
        "dfc","sfc","vbr","pcr","usp",
        "d0","d1","d2","d3","d4","d5","d6","d7",
        "a0","a1","a2","a3","a4","a5","a6","a7",
        "sr", "pc"
    };

    uint32_t offs = 0;
    for (int i=0; i<sizeof(regnames)/sizeof(char*); i++) {
        if (strcmp(regnames[i], name) == 0) {
            return (uint32_t*) (offs + (uint32_t)regs);
        }
        offs += ((strcmp(regnames[i], "sr") == 0) ? 2 : 4);
    }
    return 0;
}

static bool detectTos() {
    
    extern uint32_t atari_DetectTos();
    return atari_DetectTos();
}

static uint32_t getSerialFile(uint8_t* data) {
    uint32_t data_start = (uint32_t)data;
    printf("Waiting for serial upload @ %d bps...\n", uart_get_baud());
    *data++ = uart_recv();
    printf("Receiving file");
    uint32_t silent = 0;
    uint32_t period = 0;
    uint32_t timeout = 1000000;
    while (silent < timeout) {
        int v = uart_recvChar();
        silent++;
        if (v >= 0) {
            silent = 0;
            *data++ = (uint8_t) (v & 0xff);
            period = (period + 1) & ((16 * 1024) - 1);
            if (period == 0) { putchar('.'); }
        }
    }

    uint32_t size = (uint32_t)data - (uint32_t)data_start;
    printf("\nReceived %d bytes\n", size);
    while(uart_recvChar() >= 0) {}
    return size;
}

//-----------------------------------------------------------------------
// reset
//-----------------------------------------------------------------------
static void cmdReset(int args, char* argv[]) {
    extern void start(); start();
}


//-----------------------------------------------------------------------
// run
//-----------------------------------------------------------------------
static void cmdRun(int args, char* argv[])
{
    if (args > 1) {
        cpu_Call(strtoul(argv[1]));
    }
}


//-----------------------------------------------------------------------
// peek/poke
//-----------------------------------------------------------------------
static void cmdPeekPoke(int args, char* argv[]) {
    uint32_t addr = strtoul(argv[1]);
    if (args > 2) {
        uint32_t val = strtoul(argv[2]);
        switch (argv[0][1])
        {
            case 'l': { cpu_SafeWriteLong(addr, (uint32_t)val); } break;
            case 'w': { cpu_SafeWriteWord(addr, (uint16_t)val); } break;
            default:  { cpu_SafeWriteByte(addr, (uint8_t)val);  } break;
        }
    } else {
        switch (argv[0][1])
        {
            case 'l': { uint32_t val = cpu_SafeReadLong(addr); fmt("$%l\n", val); } break;
            case 'w': { uint16_t val = cpu_SafeReadWord(addr); fmt("$%w\n", val); } break;
            default:  { uint8_t  val = cpu_SafeReadByte(addr); fmt("$%b\n", val); } break;
        }
    }
}


//-----------------------------------------------------------------------
// dump
//-----------------------------------------------------------------------
static void cmdDump(int args, char* argv[])
{
    uint32_t addr = dump_old_addr;
    if (args >= 2) {
        uint32_t* regptr = getRegPtr(cpuregs, argv[1]);
        addr = regptr ? *regptr : strtoul(argv[1]);
    }
    uint32_t size = (args < 3) ? dump_old_size : strtoul(argv[2]);
    if (size == 0)              size = 256;
    else if (size > (16*256))   size = 16*256;
    else if (size < (16*1))     size = 16*1;
    dump_old_addr = addr + size;
    dump_old_size = size;
    hexdump((uint8_t *)addr, addr, size, 'b');
}


//-----------------------------------------------------------------------
// disasm
//-----------------------------------------------------------------------
static void cmdDisasm(int args, char* argv[])
{
    int i, n;
	struct DisasmPara_68k dp;
	static char opcode[16];
	static char operands[128];

    uint32_t addr = dasm_old_addr;
    if (args >= 2) {
        uint32_t* regptr = getRegPtr(cpuregs, argv[1]);
        addr = regptr ? *regptr : strtoul(argv[1]);
    }
	m68k_word* p = (m68k_word*)addr;
    uint32_t size = (args < 3) ? dasm_old_size : strtoul(argv[2]);
    size = (size > 0) ? size : 8;
    dasm_old_size = size;

    dp.get_areg = 0;
    dp.find_symbol = 0;                                
    dp.opcode = opcode;
    dp.operands = operands;
    dp.radix = 16;
    for (i = 0; i<size; i++) {
        dp.instr = dp.iaddr = p;
        p = M68k_Disassemble(&dp);
        if (opcode[0] == 0) {
            strcpy(opcode, "???");
            strcpy(operands, "???");
        }
        fmt("%l: ", (uint32_t)dp.iaddr);
        for (n = 0; n < 12; n++) {
            if (opcode[n] == 0)
                break;
            putchar(opcode[n]);
        }
        for (; n < 8; n++) {
            putchar(' ');
        }
        puts(operands);
    }
    dasm_old_addr = (uint32_t)p;
}


//-----------------------------------------------------------------------
// breakpoints
//-----------------------------------------------------------------------
static void cmdBreakpoint(int args, char* argv[]) {
    // todo
}


//-----------------------------------------------------------------------
// rtc
//-----------------------------------------------------------------------
static void cmdRtc(int args, char* argv[])
{
    uint8_t regs[RTC_RAM_END];
    if (args > 1) {
        if (strcmp(argv[1], "clear") == 0) {
            rtc_ClearRam();
            cfg_Reset();
        }
        else if (strcmp(argv[1], "reset") == 0) {
            rtc_Reset();
            cfg_Reset();
        }
    }
    rtc_Read(0x00, regs, RTC_RAM_END);
    hexdump(regs, 0, 0x40, 'b');
}


//-----------------------------------------------------------------------
// config
//-----------------------------------------------------------------------
static void cmdCfg(int args, char* argv[])
{
    if (args < 2)
    {
        /* list configs */
        for (int i=0; i<cfg_Num(); i++) {
            const cfg_entry_t* c = cfg_Get(i);
            if (c) {
                /*
                if (c->opts) {
                    fmt(" %s : %d [", c->name, cfg_GetValue(c));
                    for (int j=0; j<=c->max; j++) {
                        fmt("%d:%s", j, c->opts[j]);
                        if (j < c->max) { fmt(" "); }
                    }
                    fmt("]\n");
                } else*/ {
                    uint32_t v = cfg_GetValue(c);
                    fmt(" %s : %d [%d-%d]\n", c->name, v, c->min, c->max);
                }
            }
        }        
    }
    else if (args < 3)
    {
        /* read config */
        const cfg_entry_t* e = cfg_Find(argv[1]);
        if (e) {
            uint32_t v = cfg_GetValue(e);
            printf("$%x\n", v);
        }
    }
    else {
        /* write config */
        cfg_SetValue(cfg_Find(argv[1]), strtoul(argv[2]));
    }
}


//-----------------------------------------------------------------------
// cookie
//-----------------------------------------------------------------------
static void cmdCookie(int args, char* argv[]) {
    if (detectTos())
    {
        if (args == 2) {
            /* read cookie */
            char* id = argv[1];
            uint32_t cid = *((uint32_t*)id);
            if (*id == '$' || (strlen(id) != 4)) { cid = strtoul(id); }
            volatile uint32_t* p = *((volatile uint32_t**)0x5a0);
            while (p && p[0]) {
                if (p[0] == cid) {
                    char b0 = (p[0] >> 24) & 0xff; b0 = isprint(b0) ? b0 : ' ';
                    char b1 = (p[0] >> 16) & 0xff; b1 = isprint(b1) ? b1 : ' ';
                    char b2 = (p[0] >>  8) & 0xff; b2 = isprint(b2) ? b2 : ' ';
                    char b3 = (p[0] >>  0) & 0xff; b3 = isprint(b3) ? b3 : ' ';
                    printf("[%c%c%c%c] : $%08x : $%08x\n", b0, b1, b2, b3, p[0], p[1]);
                    break;
                }
                p += 2;
            }
        } else if (args == 3) {
            /* write cookie */
            char* id = argv[1];
            char* vl = argv[2];
            uint32_t cvl = strtoul(vl);
            uint32_t cid = *((uint32_t*)id);
            if (*id == '$' || (strlen(id) != 4)) { cid = strtoul(id); }
            volatile uint32_t* p = *((volatile uint32_t**)0x5a0);
            while (p && p[0]) {
                if (p[0] == cid) {
                    p[1] = cvl;
                    break;
                }
                p += 2;
            }
        } else {
            /* list cookies */
            volatile uint32_t* p = *((volatile uint32_t**)0x5a0);
            while (p && p[0]) {
                char b0 = (p[0] >> 24) & 0xff; b0 = isprint(b0) ? b0 : ' ';
                char b1 = (p[0] >> 16) & 0xff; b1 = isprint(b1) ? b1 : ' ';
                char b2 = (p[0] >>  8) & 0xff; b2 = isprint(b2) ? b2 : ' ';
                char b3 = (p[0] >>  0) & 0xff; b3 = isprint(b3) ? b3 : ' ';
                printf("[%c%c%c%c] : $%08x : $%08x\n", b0, b1, b2, b3, p[0], p[1]);
                p += 2;
            }
        }
    }
}


//-----------------------------------------------------------------------
// vga
//-----------------------------------------------------------------------
static void cmdVga(int args, char* argv[])
{
    if (args < 2) {
        puts(   "Commands:\n"
                "  vga init\n"
                "  vga test" );
    } else {
        if (strcmp(argv[1], "init") == 0) {
            vga_Init();
        } else if (strcmp(argv[1], "test") == 0) {
            vga_Test();
        }
    }
}


//-----------------------------------------------------------------------
// ikbd
//-----------------------------------------------------------------------
static void cmdKbd(int args, char* argv[])
{
    bool ckbd = (ikbd_Version() & 0xF0) ? true : false;
    if (args < 2) {
        // all controllers
        puts(   "Commands:\n"
                "  kbd info\n"
                "  kbd reset");
                // ckbd specifics
        if (ckbd) {
        puts(   "  kbd hardreset\n"
                "  kbd prog\n"
                "  kbd flash\n"
                "  kbd get <idx>\n"
                "  kbd set <idx> <val>\n"
                "  kbd save\n"
                "  kbd clear");
        }
    } else {
        // all controllers
        if (strcmp(argv[1], "info") == 0) {
            ikbd_Info();
        } else if (strcmp(argv[1], "reset") == 0) {
            ikbd_Reset(0);
        }
        // ckbd specifics
        if (ckbd) {
            if (strcmp(argv[1], "hardreset") == 0) {
                ikbd_HardReset(false);
            } else if (strcmp(argv[1], "prog") == 0) {
                ikbd_HardReset(true);
            } else if (strcmp(argv[1], "flash") == 0) {
                uint32_t ipl = cpu_SetIPL(7);
                uint8_t* data = (uint8_t*)0x00600000;
                uint32_t size = getSerialFile(data);
                if (size >= 1024) {
                    size = (size + 1023) & ~1023;
                    ikbd_Flash(data, size);
                }
                cpu_SetIPL(ipl);
            } else if ((strcmp(argv[1], "get") == 0) && (args > 2)) {
				uint8_t d0, d1, d2, d3;
				uint8_t i = (uint8_t)(strtoul(argv[2]));
				if (ikbd_ReadSetting(i, &d0, &d1, &d2, &d3) == i) {
					printf("%02x : %02x %02x %02x %02x\n", i, d0, d1, d2, d3);
				} else {
					printf("failed.");
				}
            } else if ((strcmp(argv[1], "set") == 0) && (args > 3)){
                ikbd_WriteSetting(strtoul(argv[2]), strtoul(argv[3]));
            } else if (strcmp(argv[1], "save") == 0) {
                ikbd_SaveSettings();
            } else if (strcmp(argv[1], "clear") == 0) {
                ikbd_ClearSettings();
            }
        }
    }
}


//-----------------------------------------------------------------------
// pram
//-----------------------------------------------------------------------
static void cmdPram(int args, char* argv[])
{
    bool print_used = false;
    bool print_help = false;

    if (args < 2) {
        print_help = true;
        print_used = true;
    } else {
        if (strcmp(argv[1], "list") == 0) {
            uint16_t val;
            for (int i=1; i<255; i++) {
                if (pram_GetIfExist(i, &val)) {
                    printf("%02x %04x\n", i, val);
                }
            }
            print_used = true;
        } else if ((strcmp(argv[1], "get") == 0) && (args > 2)) {
            uint8_t idx = strtoul(argv[2]);
            printf("%02x %04x\n", idx, pram_Get(idx));
        } else if ((strcmp(argv[1], "set") == 0) && (args > 3)){
            uint8_t idx = strtoul(argv[2]);
            uint16_t val = strtoul(argv[3]);
            pram_Set(idx, val);
        } else if (strcmp(argv[1], "compact") == 0) {
            pram_Compact();
            print_used = true;
        } else if (strcmp(argv[1], "clear") == 0) {
            pram_Clear();
            print_used = true;
        }
    }

    if (print_used) {
        uint32_t total, used;
        pram_Capacity(&total, &used);
        printf("Used %d / %d\n", used, total);
    }

    if (print_help) {
        rvtoc_t* toc = sys_GetToc(RV_TOC__CFG);
        printf("Addr %08x\n", toc ? toc->start : 0);
        puts(   "Commands:\n"
                "  pram get [idx]\n"
                "  pram set [idx] [val]\n"
                "  pram list\n"
                "  pram compact\n"
                "  pram clear");

    }
}

//-----------------------------------------------------------------------
// flash
//-----------------------------------------------------------------------
static void cmdFlash(int args, char* argv[])
{
    uint32_t ipl = cpu_SetIPL(7);
    uint8_t* data = (uint8_t*)0x00600000;
    uint32_t size = getSerialFile(data);
    size = (size + 3) & ~3;
    if (size >= 1024) {
        flash_Program(data, size);
    }
    cpu_SetIPL(ipl);
}

//-----------------------------------------------------------------------
// srec
//-----------------------------------------------------------------------

static int srec_sum __attribute__((aligned(4)));
#define srec_mem_start  0x00600000
#define srec_mem_end    0x00800000

static uint8_t srec_get_nyb()
{
    for (;;)
    {
        int c = getchar();
        switch (c)
        {
        case -1:
            break;
        case '0'...'9':
            return c - '0';
        case 'a'...'f':
            return c - 'a' + 10;
        case 'A'...'F':
            return c - 'A' + 10;
        default:
            puts("srec: bad digit");
            return 0;
        }
    }
}

static uint8_t srec_get_byte()
{
    uint8_t tmp = srec_get_nyb() << 4;
    tmp += srec_get_nyb();
    srec_sum += tmp;
    return tmp;
}

static uint32_t srec_get_long()
{
    uint32_t tmp = srec_get_byte() << 24;
    tmp += srec_get_byte() << 16;
    tmp += srec_get_byte() << 8;
    return tmp + srec_get_byte();
}
static void srec_s7(uint32_t address_offset, uint32_t low_address, uint32_t high_address)
{
    // check S7 record length
    if (srec_get_byte() != 5)
    {
        puts("srec: S7 bad length");
        return;
    }

    // get S7 record address
    uint32_t address = srec_get_long();

    // get/discard sum byte
    (void)srec_get_byte();

    // discard any additional bytes
    while (getchar() >= 0);

    // if no offset, upload was to DRAM - run it
    if (address_offset == 0)
    {
        if ((address < low_address) || (address >= (high_address - 2)))
        {
            puts("srec: S7 bad address");
            return;
        }

        fmt("S-record upload complete at address %p\n", address);
        if (1) {
            cpu_Call(address);
        }
    }
    else
    {
        // otherwise we just received something to be flashed...
        flash_Program((void*)srec_mem_start, (high_address - low_address));
    }
}

static void cmdSrec(int args, char* argv[])
{
    uint32_t address_offset = 0;
    uint32_t low_address = 0;
    uint32_t high_address =0;

    for (;;)
    {
        // wait for 'S'
        for (;;)
        {
            int c = getchar();
            if (c == 'S') break;
            switch (c)
            {
            case -1:
            case '\r':
            case '\n':
                break;
            default:
                puts("srec: sync lost");
                return;
            }
        }
        srec_sum = 0;

        // get record type
        for (;;)
        {
            int c = getchar();
            if (c == '3') break;
            if (c == '7')
            {
                srec_s7(address_offset, low_address, high_address);
                return;
            }
            if (c != -1)
            {
                puts("srec: sync lost");
                return;
            }
        }

        // get S3 record length
        int srec_len = srec_get_byte();
        if (srec_len < 5) 
        {
            puts("srec: S3 bad length");
            return;
        }

        // get S3 record address
        uint32_t address = srec_get_long() - address_offset;
        srec_len -= 4;
        if (low_address == 0) {
            if (address >= ROM_ADDR)
            {
                address_offset = ROM_ADDR - srec_mem_start;
                address -= address_offset;
            }
            low_address = address;
        }
        if ((address < srec_mem_start) || (address >= srec_mem_end))
        {
            puts("srec: address out of range");
            return;
        }

        // get data bytes
        while (srec_len-- > 1)
        {
            uint8_t b = srec_get_byte();
            *(uint8_t *)address++ = b;
        }
        if (address > high_address) {
            high_address = address;
        }

        // get/discard sum byte
        (void)srec_get_byte();

        // validate checksum
        if ((srec_sum & 0xff) != 0xff)
        {
            puts("srec: bad checksum");
            return;
        }
    }
}


//-----------------------------------------------------------------------

static void showRegs(regs_t* regs)
{
    if (!regs)
        return;
    fmt("\n d0: %l  d2: %l  d4: %l  d6: %l", regs->d0, regs->d2, regs->d4, regs->d6);
    fmt("\n d1: %l  d3: %l  d5: %l  d7: %l", regs->d1, regs->d3, regs->d5, regs->d7);
    fmt("\n a0: %l  a2: %l  a4: %l  a6: %l", regs->a0, regs->a2, regs->a4, regs->a6);
    fmt("\n a1: %l  a3: %l  a5: %l  a7: %l", regs->a1, regs->a3, regs->a5, regs->a7);
    fmt("\n pc: %l  sr: %w     vbr: %l usp: %l", regs->pc, regs->sr, regs->vbr, regs->usp);
    fmt("\nsfc: %w     dfc: %w     srp: %l urp: %l", regs->sfc, regs->dfc, regs->srp, regs->urp);
    fmt("\ndt0: %l dt1: %l it0: %l it1: %l", regs->dtt0, regs->dtt1, regs->itt0, regs->itt1);
    fmt("\n tc: %l pcr: %l bcr: %l ccr: %l\n", regs->tc, regs->pcr, regs->buscr, regs->cacr);
}

static void cmdRegs(int args, char* argv[]) {
    if (args > 2) {
        uint32_t* rp = getRegPtr(cpuregs, argv[1]);
        if (rp == (uint32_t*)&cpuregs->sr) {
            *((uint16_t*)rp) = strtoul(argv[2]);
        }
        else if ((rp >= &cpuregs->d0) && (rp != &cpuregs->a7)) {
            *((uint32_t*)rp) = strtoul(argv[2]);
        }
    }
    showRegs(cpuregs);
}

static void showHelp()
{
    puts("Commands:\n"
         "  x                    : exit monitor\n"
         "  r                    : show registers\n"
         "  pb    [addr] {val}   : peek/poke byte\n"
         "  pw    [addr] {val}   : peek/poke word\n"
         "  pl    [addr] {val}   : peek/poke long\n"
         "  d     [addr] {len}   : dump memory\n"
         "  a     [addr] {len}   : disassemble");
#if 0         
    puts(
         "  b  {addr}         : breakpoint");
#endif         
    if (detectTos()) { puts(
         "  c     {id} {val}     : cookie (TOS)");
    }
    puts(
         "  rtc   {clear/reset}  : dump/clear/reset rtc\n"
         "  pram  {cmd} {opt}    : pram commands\n"
         "  vga   {cmd} {opt}    : screen commands\n"
         "  kbd   {cmd} {opt}    : ikbd commands\n"
         "  cfg   {opt} {val}    : list/get/set option\n"
         "  run   [addr]         : call program at address\n"
         "  flash                : flash rom image over serial\n"
         "  reset                : reset computer");
}


uint16_t mon_Parse()
{
    
    // convert whitespaces to 0 as argument delimiters
    size_t monBufferSize = strlen(monBuffer);
    for (int i=0; i<monBufferSize; i++) {
        if (monBuffer[i] <= 32 || monBuffer[i] >= 127) {
            monBuffer[i] = 0;
        }
    }

    // parse command arguments
    // XXX TODO use scan()
    int args = 0;
    char* argv[8];

    uint16_t exit = 0;
    uint32_t start = 0;
    for (int i=0; i<8; i++) {
        argv[i] = 0;
        // skip whitespaces
        while ((start < monBufferSize) && (monBuffer[start] == 0)) {
            start++;
        }
        // find length
        if (start < monBufferSize) {
            uint32_t end = start;
            while ((end < monBufferSize) && (monBuffer[end] != 0)) {
                end++;
            }
            uint32_t size = end - start;
            if (size > 0) {
                argv[i] = (char*)&monBuffer[start];
                start += size;
                args++;
            }
        }
    }

    // execute command
    if (args > 0)
    {
        if (strcmp(argv[0], "x") == 0)              { exit = 1; }
        else if (strcmp(argv[0], "r") == 0)         { cmdRegs(args, argv); }
        else if (strcmp(argv[0], "reset") == 0)     { cmdReset(args, argv); }
        else if (strcmp(argv[0], "flash") == 0)     { cmdFlash(args, argv); }
        else if (strcmp(argv[0], "d") == 0)         { cmdDump(args, argv); }
        else if (strcmp(argv[0], "a") == 0)         { cmdDisasm(args, argv); }
        else if (strcmp(argv[0], "b") == 0)         { cmdBreakpoint(args, argv); }
        else if (strcmp(argv[0], "pb") == 0)        { cmdPeekPoke(args, argv); }
        else if (strcmp(argv[0], "pw") == 0)        { cmdPeekPoke(args, argv); }
        else if (strcmp(argv[0], "pl") == 0)        { cmdPeekPoke(args, argv); }
        else if (strcmp(argv[0], "c") == 0)         { cmdCookie(args, argv); }
        else if (strcmp(argv[0], "rtc") == 0)       { cmdRtc(args, argv); }
        else if (strcmp(argv[0], "cfg") == 0)       { cmdCfg(args, argv); }
        else if (strcmp(argv[0], "vga") == 0)       { cmdVga(args, argv); }
        else if (strcmp(argv[0], "kbd") == 0)       { cmdKbd(args, argv); }
        else if (strcmp(argv[0], "pram") == 0)      { cmdPram(args, argv); }
        else if (strcmp(argv[0], "run") == 0)       { cmdRun(args, argv); }
        else if (strncmp(argv[0], "S0", 2) == 0)    { cmdSrec(args, argv); }
        else                                        { showHelp(); }
    }
    return exit;
}


void mon_Main(regs_t* regs)
{
    printf("\n# Raven monitor %06x #\n", VERSION);
    cpuregs = regs;
    showRegs(regs);
    putchar('\n');
/*    
    showHelp();
    putchar('\n');
*/
/*
    mem_Info();
*/
    uint16_t exit = 0;
    while(exit == 0)
    {
        putchar('>');
        putchar(' ');

        if (gets(monBuffer, sizeof(monBuffer)) == NULL) {
            continue;
        }

        exit = mon_Parse();
    }
}

void mon_MainOnce(regs_t* regs)
{
    cpuregs = regs;
    cpu_SetNMI(mon_Main);
    mon_Parse();
}

void mon_Exec(const char* s)
{
    if (s && *s) {
        strcpy(monBuffer, s);
        cpu_SetNMI(mon_MainOnce);
        cpu_TriggerNMI();
    } else {
        cpu_SetNMI(mon_Main);
        cpu_TriggerNMI();
    }
}

void mon_Start()
{
    cpu_TriggerNMI();
}

bool mon_Init()
{
    dump_old_addr = 0x00000000;
    dump_old_size = 256;
    dasm_old_addr = 0x40000400;
    dasm_old_size = 16;

    cpu_SetNMI(mon_Main);
    return true;
}

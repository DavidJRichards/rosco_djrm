#include <stddef.h>
#include <string.h>
#include <ctype.h>
#include "easy68k/easy68k.h"
#include "term.h"
#include "symbols.h"

typedef struct {
    uint32_t addr;
    const char *name;
    const char *desc;
} rosco_sym_t;

/* Kept sorted by `addr` ascending so lookup_rosco_addr() runs in O(log N) */
static const rosco_sym_t rosco_syms[] = {/* 1. 680x0 CPU Exception Vectors ($00000000 - $000000BF) */
                                         {0x00000000UL, "VEC_RESET_SSP", "Initial Supervisor Stack Pointer"},
                                         {0x00000004UL, "VEC_RESET_PC", "Initial Reset Program Counter"},
                                         {0x00000008UL, "VEC_BUS_ERROR", "Bus Error Exception Vector"},
                                         {0x0000000CUL, "VEC_ADDR_ERROR", "Address Error Exception Vector"},
                                         {0x00000010UL, "VEC_ILLEGAL_INST", "Illegal Instruction Vector"},
                                         {0x00000014UL, "VEC_ZERO_DIV", "Zero Divide Vector"},
                                         {0x00000018UL, "VEC_CHK", "CHK / CHK2 Instruction Vector"},
                                         {0x0000001CUL, "VEC_TRAPV", "TRAPV / cpTRAPcc Vector"},
                                         {0x00000020UL, "VEC_PRIV_VIOL", "Privilege Violation Vector"},
                                         {0x00000024UL, "VEC_TRACE", "68030 Hardware Trace Exception Vector"},
                                         {0x00000028UL, "VEC_LINE_A", "Line 1010 Emulator Vector"},
                                         {0x0000002CUL, "VEC_LINE_F", "Line 1111 Emulator Vector"},
                                         {0x00000034UL, "VEC_COPROC_PROTO", "Coprocessor Protocol Violation"},
                                         {0x00000038UL, "VEC_FORMAT_ERR", "Format Error Vector"},
                                         {0x0000003CUL, "VEC_UNINIT_INT", "Uninitialized Interrupt Vector"},
                                         {0x00000060UL, "VEC_SPURIOUS_INT", "Spurious Interrupt Vector"},
                                         {0x00000064UL, "VEC_LEVEL1_INT", "Level 1 Autovector Interrupt"},
                                         {0x00000068UL, "VEC_LEVEL2_INT", "Level 2 Interrupt (DS1307 1Hz SQW)"},
                                         {0x0000006CUL, "VEC_LEVEL3_INT", "Level 3 Interrupt (100Hz System Tick)"},
                                         {0x00000070UL, "VEC_LEVEL4_INT", "Level 4 Autovector Interrupt"},
                                         {0x00000074UL, "VEC_LEVEL5_INT", "Level 5 Autovector Interrupt"},
                                         {0x00000078UL, "VEC_LEVEL6_INT", "Level 6 Autovector Interrupt"},
                                         {0x0000007CUL, "VEC_LEVEL7_NMI", "Level 7 Non-Maskable Interrupt"},
                                         {0x00000080UL, "VEC_TRAP0", "TRAP #0 Vector"},
                                         {0x00000084UL, "VEC_TRAP1_GEMDOS", "TRAP #1 Vector (GEMDOS)"},
                                         {0x00000088UL, "VEC_TRAP2_AES_VDI", "TRAP #2 Vector (AES/VDI)"},
                                         {0x0000008CUL, "VEC_TRAP3", "TRAP #3 Vector"},
                                         {0x00000090UL, "VEC_TRAP4", "TRAP #4 Vector"},
                                         {0x00000094UL, "VEC_TRAP5", "TRAP #5 Vector"},
                                         {0x00000098UL, "VEC_TRAP6", "TRAP #6 Vector"},
                                         {0x0000009CUL, "VEC_TRAP7", "TRAP #7 Vector"},
                                         {0x000000A0UL, "VEC_TRAP8", "TRAP #8 Vector"},
                                         {0x000000A4UL, "VEC_TRAP9", "TRAP #9 Vector"},
                                         {0x000000A8UL, "VEC_TRAP10", "TRAP #10 Vector"},
                                         {0x000000ACUL, "VEC_TRAP11", "TRAP #11 Vector"},
                                         {0x000000B0UL, "VEC_TRAP12", "TRAP #12 Vector (memmon Breakpoint)"},
                                         {0x000000B4UL, "VEC_TRAP13_BIOS", "TRAP #13 Vector (Firmware BIOS/SD)"},
                                         {0x000000B8UL, "VEC_TRAP14_XBIOS", "TRAP #14 Vector (Firmware EFP)"},
                                         {0x000000BCUL, "VEC_TRAP15_E68K", "TRAP #15 Vector (Easy68K I/O)"},

                                         {0x000003F4UL, "RTC_IRQ_CNT", "Resident 1Hz RTC IRQ2 Counter"},
                                         /* 2. rosco_m68k System Data Block & EFPs ($00000400 - $00028000) */
                                         {0x00000400UL, "SDB_MAGIC", "System Data Block Magic"},
                                         {0x00000404UL, "SDB_STATUS", "System Status Flags"},
                                         {0x00000408UL, "SDB_RSRVD_408", "System Data Block Reserved"},
                                         {0x0000040CUL, "_TIMER_100HZ", "Firmware 100Hz System Tick Counter"},
                                         {0x00000410UL, "SDB_UPTIME_TICKS", "System Uptime Ticks"},
                                         {0x00000414UL, "SDB_MEMSIZE", "Detected RAM Size"},
                                         {0x00000418UL, "SDB_UART_BASE", "Active Console UART Base"},
                                         {0x0000041CUL, "SDB_CPU_INFO", "Firmware CPU Type & Speed Info"},
                                         {0x00000420UL, "SDB_FW_VERSION", "Firmware Version"},
                                         {0x00000440UL, "EFP_PRINT", "EFP: Print String"},
                                         {0x00000444UL, "EFP_PRINTLN", "EFP: Print String + CRLF"},
                                         {0x00000448UL, "EFP_PRINTCHAR", "EFP: Print Character"},
                                         {0x0000044CUL, "EFP_HALT", "EFP: Halt CPU"},
                                         {0x00000450UL, "EFP_SENDCHAR", "EFP: Send Serial Character"},
                                         {0x00000454UL, "EFP_RECVCHAR", "EFP: Receive Serial Character"},
                                         {0x00000458UL, "EFP_CLRSCR", "EFP: Clear Screen"},
                                         {0x0000045CUL, "EFP_MOVEXY", "EFP: Move Cursor XY"},
                                         {0x00000460UL, "EFP_SETCURSOR", "EFP: Set Cursor Visibility"},
                                         {0x00000464UL, "EFP_CHECKCHAR", "EFP: Check Serial RX Ready"},
                                         {0x00000468UL, "EFP_PROGLOAD", "EFP: Program Loader"},
                                         {0x0000046CUL, "EFP_SD_INIT", "EFP: SD Card Init"},
                                         {0x00000470UL, "EFP_SD_READ", "EFP: SD Card Block Read"},
                                         {0x00000474UL, "EFP_SD_WRITE", "EFP: SD Card Block Write"},
                                         {0x00000478UL, "EFP_ATA_INIT", "EFP: ATA Init"},
                                         {0x0000047CUL, "EFP_ATA_READ", "EFP: ATA Block Read"},
                                         {0x00000480UL, "EFP_ATA_WRITE", "EFP: ATA Block Write"},
                                         {0x00000484UL, "EFP_ATA_IDENT", "EFP: ATA Identify"},
                                         {0x00000488UL, "EFP_KBD_INIT", "EFP: Keyboard Init"},
                                         {0x0000048CUL, "EFP_KBD_READ", "EFP: Keyboard Read"},
                                         {0x00000490UL, "EFP_PROG_EXIT", "EFP: Program Exit"},
                                         {0x00028000UL, "_LOAD_ADDRESS", "Standard roscode1.bin RAM Load Address"},
                                         // cut
                                         /* 3. ROM, Onboard DUART & Dual-PLD Expansion Board ($00E00000 - $00F8001F) */
                                         {0x00E00000UL, "ROM_BASE", "Onboard Firmware Flash ROM Base"},
                                         {0x00E10000UL, "EMUTOS_ROM_BASE", "EmuTOS ROM Entry / Image Base"},
                                         {0x00F00000UL, "IO_BASE", "Onboard I/O Space Base"},
                                         {0x00F00001UL, "DUART_MRA", "DUART Channel A Mode Register"},
                                         {0x00F00003UL, "DUART_SRA", "DUART Channel A Status / Clock Select"},
                                         {0x00F00005UL, "DUART_CRA", "DUART Channel A Command Register"},
                                         {0x00F00007UL, "DUART_RBA_TBA", "DUART Channel A Rx/Tx Holding Register"},
                                         {0x00F00009UL, "DUART_IPCR_ACR", "DUART Input Port Change / Aux Control"},
                                         {0x00F0000BUL, "DUART_ISR_IMR", "DUART Interrupt Status / Mask Register"},
                                         {0x00F0000DUL, "DUART_CUR_CTUR", "DUART Counter/Timer Upper Register"},
                                         {0x00F0000FUL, "DUART_CLR_CTLR", "DUART Counter/Timer Lower Register"},
                                         {0x00F00011UL, "DUART_MRB", "DUART Channel B Mode Register"},
                                         {0x00F00013UL, "DUART_SRB_CSRB", "DUART Channel B Status / Clock Select"},
                                         {0x00F00015UL, "DUART_CRB", "DUART Channel B Command Register"},
                                         {0x00F00017UL, "DUART_RBB_TBB", "DUART Channel B Rx/Tx Holding Register"},
                                         {0x00F00019UL, "DUART_IVR", "DUART Interrupt Vector Register"},
                                         {0x00F0001BUL, "DUART_IP_OPCR", "DUART Input Port / Output Port Config"},
                                         {0x00F0001DUL, "DUART_OPR_SET", "DUART Output Port Bit Set (0x08=Red LED)"},
                                         {0x00F0001FUL, "DUART_OPR_CLR", "DUART Output Port Bit Clear"},
                                         {0x00F00043UL, "PLD1_SER_IO", "PLD1 Serial: Bit0=SDA, Bit1=SCL, Bit2=OW_DQ"},
                                         {0x00F0004DUL, "PLD1_BTN_RD", "PLD1 Input: Bit1=Button (Active Low)"},
                                         {0x00F0004FUL, "PLD1_OW_RD", "PLD1 Input: Bit0=SDA_LATCH, Bit1=OW_DQ"},
                                         {0x00F00051UL, "PAR_IN_A", "PLD2 Port A In  (74HCT541 #1 Switches)"},
                                         {0x00F00053UL, "PAR_OUT_A", "PLD2 Port A Out (74HCT574 #1 LEDs)"},
                                         {0x00F00055UL, "PAR_IN_B", "PLD2 Port B In  (74HCT541 #2)"},
                                         {0x00F00057UL, "PAR_OUT_B", "PLD2 Port B Out (74HCT574 #2)"},
                                         {0x00F80000UL, "EXP_IO_BASE", "Expansion I/O Space Base"},
                                         {0x00F80001UL, "EXP_DUART_MRA", "Expansion DUART MRA"},
                                         {0x00F80003UL, "EXP_DUART_SRA", "Expansion DUART SRA/CSRA"},
                                         {0x00F80005UL, "EXP_DUART_CRA", "Expansion DUART CRA"},
                                         {0x00F80007UL, "EXP_DUART_RBA_TBA", "Expansion DUART RBA/TBA"},
                                         {0x00F80009UL, "EXP_DUART_IPCR_ACR", "Expansion DUART IPCR/ACR"},
                                         {0x00F8000BUL, "EXP_DUART_ISR_IMR", "Expansion DUART ISR/IMR"},
                                         {0x00F8000DUL, "EXP_DUART_CUR_CTUR", "Expansion DUART CUR/CTUR"},
                                         {0x00F8000FUL, "EXP_DUART_CLR_CTLR", "Expansion DUART CLR/CTLR"},
                                         {0x00F80011UL, "EXP_DUART_MRB", "Expansion DUART MRB"},
                                         {0x00F80013UL, "EXP_DUART_SRB_CSRB", "Expansion DUART SRB/CSRB"},
                                         {0x00F80015UL, "EXP_DUART_CRB", "Expansion DUART CRB"},
                                         {0x00F80017UL, "EXP_DUART_RBB_TBB", "Expansion DUART RBB/TBB"},
                                         {0x00F80019UL, "EXP_DUART_IVR", "Expansion DUART IVR"},
                                         {0x00F8001BUL, "EXP_DUART_IP_OPCR", "Expansion DUART IP/OPCR"},
                                         {0x00F8001DUL, "EXP_DUART_OPR_SET", "Expansion DUART OPR Set"},
                                         {0x00F8001FUL, "EXP_DUART_OPR_CLR", "Expansion DUART OPR Clear"},

                                         /* 4. Atari ST / EmuTOS Hardware Registers ($FFFF8000 - $FFFFFC06) */
                                         {0xFFFF8001UL, "ST_MEMCONF", "Atari ST Memory Configuration"},
                                         {0xFFFF8201UL, "ST_VBASEHI", "Atari ST Video Base High"},
                                         {0xFFFF8203UL, "ST_VBASEMID", "Atari ST Video Base Mid"},
                                         {0xFFFF8205UL, "ST_VCOUNTHI", "Atari ST Video Address Counter High"},
                                         {0xFFFF8207UL, "ST_VCOUNTMID", "Atari ST Video Address Counter Mid"},
                                         {0xFFFF8209UL, "ST_VCOUNTLOW", "Atari ST Video Address Counter Low"},
                                         {0xFFFF820AUL, "ST_SYNCMODE", "Atari ST Sync Mode"},
                                         {0xFFFF820DUL, "ST_VBASELOW", "Atari ST Video Base Low"},
                                         {0xFFFF8240UL, "ST_PALETTE0", "Atari ST Palette Register 0"},
                                         {0xFFFF8260UL, "ST_SHIFTMODE", "Atari ST Shifter Resolution Mode"},
                                         {0xFFFF8604UL, "ST_DMA_DATA", "Atari ST DMA / FDC Data"},
                                         {0xFFFF8606UL, "ST_DMA_STATUS", "Atari ST DMA / FDC Status"},
                                         {0xFFFF8609UL, "ST_DMA_ADDR_HI", "Atari ST DMA Address High"},
                                         {0xFFFF860BUL, "ST_DMA_ADDR_MID", "Atari ST DMA Address Mid"},
                                         {0xFFFF860DUL, "ST_DMA_ADDR_LO", "Atari ST DMA Address Low"},
                                         {0xFFFF8800UL, "ST_PSG_RD_SEL", "YM2149 PSG Register Select / Read"},
                                         {0xFFFF8802UL, "ST_PSG_WR", "YM2149 PSG Write Data"},
                                         // cut
                                         {0xFFFFFA01UL, "MFP_GPIP", "MC68901 MFP General Purpose I/O"},
                                         {0xFFFFFA03UL, "MFP_AER", "MC68901 MFP Active Edge Register"},
                                         {0xFFFFFA05UL, "MFP_DDR", "MC68901 MFP Data Direction Register"},
                                         {0xFFFFFA07UL, "MFP_IERA", "MC68901 MFP Interrupt Enable A"},
                                         {0xFFFFFA09UL, "MFP_IERB", "MC68901 MFP Interrupt Enable B"},
                                         {0xFFFFFA0BUL, "MFP_IPRA", "MC68901 MFP Interrupt Pending A"},
                                         {0xFFFFFA0DUL, "MFP_IPRB", "MC68901 MFP Interrupt Pending B"},
                                         {0xFFFFFA0FUL, "MFP_ISRA", "MC68901 MFP Interrupt In-Service A"},
                                         {0xFFFFFA11UL, "MFP_ISRB", "MC68901 MFP Interrupt In-Service B"},
                                         {0xFFFFFA13UL, "MFP_IMRA", "MC68901 MFP Interrupt Mask A"},
                                         {0xFFFFFA15UL, "MFP_IMRB", "MC68901 MFP Interrupt Mask B"},
                                         {0xFFFFFA17UL, "MFP_VR", "MC68901 MFP Vector Register"},
                                         {0xFFFFFA19UL, "MFP_TACR", "MC68901 MFP Timer A Control"},
                                         {0xFFFFFA1BUL, "MFP_TBCR", "MC68901 MFP Timer B Control"},
                                         {0xFFFFFA1DUL, "MFP_TCDCR", "MC68901 MFP Timers C & D Control"},
                                         {0xFFFFFA1FUL, "MFP_TADR", "MC68901 MFP Timer A Data"},
                                         {0xFFFFFA21UL, "MFP_TBDR", "MC68901 MFP Timer B Data"},
                                         {0xFFFFFA23UL, "MFP_TCDR", "MC68901 MFP Timer C Data"},
                                         {0xFFFFFA25UL, "MFP_TDDR", "MC68901 MFP Timer D Data"},
                                         {0xFFFFFA27UL, "MFP_SCR", "MC68901 MFP Sync Character"},
                                         {0xFFFFFA29UL, "MFP_UCR", "MC68901 MFP USART Control"},
                                         {0xFFFFFA2BUL, "MFP_RSR", "MC68901 MFP Receiver Status"},
                                         {0xFFFFFA2DUL, "MFP_TSR", "MC68901 MFP Transmitter Status"},
                                         {0xFFFFFA2FUL, "MFP_UDR", "MC68901 MFP USART Data"},
                                         {0xFFFFFC00UL, "ACIA_KBD_CTRL", "MC6850 Keyboard ACIA Control"},
                                         {0xFFFFFC02UL, "ACIA_KBD_DATA", "MC6850 Keyboard ACIA Data"},
                                         {0xFFFFFC04UL, "ACIA_MIDI_CTRL", "MC6850 MIDI ACIA Control"},
                                         {0xFFFFFC06UL, "ACIA_MIDI_DATA", "MC6850 MIDI ACIA Data"}};

#define NUM_ROSCO_SYMS (sizeof(rosco_syms) / sizeof(rosco_syms[0]))

static bool str_icontains(const char *haystack, const char *needle) {
    if (!needle || !*needle) return true;
    for (; *haystack; haystack++) {
        const char *h = haystack;
        const char *n = needle;
        while (*h && *n && tolower((unsigned char)*h) == tolower((unsigned char)*n)) {
            h++;
            n++;
        }
        if (!*n) return true;
    }
    return false;
}

static bool str_ieq(const char *a, const char *b) {
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
        a++;
        b++;
    }
    return *a == *b;
}

const char *lookup_rosco_addr(uint32_t addr) {
    size_t low = 0;
    size_t high = NUM_ROSCO_SYMS;
    while (low < high) {
        size_t mid = low + ((high - low) >> 1);
        if (rosco_syms[mid].addr == addr) return rosco_syms[mid].name;
        if (rosco_syms[mid].addr < addr)
            low = mid + 1;
        else
            high = mid;
    }
    return NULL;
}

bool lookup_rosco_symbol(const char *name, uint32_t *addr_out) {
    if (!name || !*name) return false;
    for (size_t i = 0; i < NUM_ROSCO_SYMS; i++) {
        if (str_ieq(rosco_syms[i].name, name)) {
            if (addr_out) *addr_out = rosco_syms[i].addr;
            return true;
        }
    }
    return false;
}

void cmd_syms(char *args) {
    while (*args == ' ' || *args == '\t')
        args++;
    uint16_t shown = 0;
    for (size_t i = 0; i < NUM_ROSCO_SYMS; i++) {
        if (!str_icontains(rosco_syms[i].name, args) && !str_icontains(rosco_syms[i].desc, args)) {
            continue;
        }
        print_hex32(rosco_syms[i].addr);
        e68Print("  ");
        e68Print((char *)rosco_syms[i].name);
        size_t pad = strlen(rosco_syms[i].name);
        while (pad++ < 22)
            print_char(' ');
        e68Println((char *)rosco_syms[i].desc);
        shown++;
    }
    if (shown == 0) {
        e68Println("  (No matching symbols)");
    }
}

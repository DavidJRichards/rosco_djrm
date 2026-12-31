#ifndef W5500_DUMP_H
#define W5500_DUMP_H

#include <stddef.h>
#include <stdint.h>

typedef uint8_t  tbyte;
typedef uint16_t tword;

typedef struct __attribute__((packed)) sCommonRegs {
    tbyte Mode;                         /* 0x0000 */
    tbyte GatewayAddress[4];            /* 0x0001..0x0004 */
    tbyte SubnetMaskAddress[4];         /* 0x0005..0x0008 */
    tbyte SourceHardwareAddress[6];     /* 0x0009..0x000E */
    tbyte SourceIP_Address[4];          /* 0x000F..0x0012 */
    tword InterruptLowLevelTimer;       /* 0x0013..0x0014 */
    tbyte Interrupt;                    /* 0x0015 */
    tbyte InterruptMask;                /* 0x0016 */
    tbyte SocketInterrupt;              /* 0x0017 */
    tbyte SocketInterruptMask;          /* 0x0018 */
    tword RetryTime;                    /* 0x0019..0x001A */
    tbyte RetryCount;                   /* 0x001B */
    tbyte PPP_LCP_RequestTimer;         /* 0x001C */
    tbyte PPP_LCP_MagicNumber;          /* 0x001D */
    tbyte PPP_DestinationMAC_Address[6];/* 0x001E..0x0023 */
    tword PPP_SessionIdentification;    /* 0x0024..0x0025 */
    tword PPP_Maximum_SegmentSize;      /* 0x0026..0x0027 */
    tbyte UnreachableIP_Address[4];     /* 0x0028..0x002B */
    tword UnreachablePort;              /* 0x002C..0x002D */
    tbyte PHY_Configuration;            /* 0x002E */
    tbyte reserved1[10];                /* 0x002F..0x0038 */
    tbyte ChipVersion;                  /* 0x0039 (Expected: 0x04) */
} tCommonRegs;

typedef struct __attribute__((packed)) sSocketRegs {
    tbyte Mode;                         /* 0x0000 */
    tbyte Command;                      /* 0x0001 */
    tbyte Interrupt;                    /* 0x0002 */
    tbyte Status;                       /* 0x0003 */
    tword SourcePort;                   /* 0x0004..0x0005 */
    tbyte DestinationHA[6];             /* 0x0006..0x000B */
    tbyte DestinationIP_Address[4];     /* 0x000C..0x000F */
    tword DestinationPort;              /* 0x0010..0x0011 */
    tword MaximumSegmentSize;           /* 0x0012..0x0013 */
    tbyte Reserved1;                    /* 0x0014 */
    tbyte IP_TOS;                       /* 0x0015 */
    tbyte IP_TTL;                       /* 0x0016 */
    tbyte Reserved2[7];                 /* 0x0017..0x001D */
    tbyte ReceiveBufferSize;            /* 0x001E */
    tbyte TransmitBufferSize;           /* 0x001F */
    tword TX_FreeSize;                  /* 0x0020..0x0021 */
    tword TX_ReadPointer;               /* 0x0022..0x0023 */
    tword TX_WritePointer;              /* 0x0024..0x0025 */
    tword RX_ReceivedSize;              /* 0x0026..0x0027 */
    tword RX_ReadPointer;               /* 0x0028..0x0029 */
    tword RX_WritePointer;              /* 0x002A..0x002B */
    tbyte InterruptMask;                /* 0x002C */
    tword FragmentOffsetInIP_Header;    /* 0x002D..0x002E */
    tbyte KeepAliveTimer;               /* 0x002F */
} tSocketRegs;

void DumpHex(const void *data, size_t size, size_t disp_addr);
void DumpCommon(const tCommonRegs *regs);
void DumpSocket(const tSocketRegs *regs);

#endif

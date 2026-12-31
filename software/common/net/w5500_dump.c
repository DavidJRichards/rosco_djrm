#include "w5500_dump.h"
#include <stdarg.h>
#include <stdio.h>
#include <machine.h>

static void dprint(const char *fmt, ...) {
    char buf[160];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    mcPrint(buf);
}

void DumpHex(const void *buf, size_t len, size_t base) {
    const uint8_t *p = (const uint8_t *)buf;
    char text[17];
    text[16] = '\0';

    for (size_t off = 0; off < len; off++) {
        size_t col = off & 0x0FU;
        if (col == 0) dprint(" %04X | ", (unsigned)(base + off));
        dprint("%02X ", p[off]);
        text[col] = (p[off] >= 0x20U && p[off] <= 0x7EU) ? (char)p[off] : '.';

        if (col == 7U) mcPrint(" ");
        if (col == 15U || off + 1U == len) {
            for (size_t pad = col + 1U; pad < 16U; pad++) {
                mcPrint("   ");
                if (pad == 7U) mcPrint(" ");
            }
            text[col + 1U] = '\0';
            dprint(" | %s\r\n", text);
        }
    }
}

void DumpCommon(const tCommonRegs *r) {
    dprint("MR=0x%02X  VERR=0x%02X  PHY=0x%02X\r\n",
           r->Mode, r->ChipVersion, r->PHY_Configuration);
    dprint("MAC=%02X:%02X:%02X:%02X:%02X:%02X\r\n",
           r->SourceHardwareAddress[0], r->SourceHardwareAddress[1],
           r->SourceHardwareAddress[2], r->SourceHardwareAddress[3],
           r->SourceHardwareAddress[4], r->SourceHardwareAddress[5]);
    dprint("IP=%u.%u.%u.%u  MASK=%u.%u.%u.%u  GW=%u.%u.%u.%u\r\n",
           r->SourceIP_Address[0], r->SourceIP_Address[1],
           r->SourceIP_Address[2], r->SourceIP_Address[3],
           r->SubnetMaskAddress[0], r->SubnetMaskAddress[1],
           r->SubnetMaskAddress[2], r->SubnetMaskAddress[3],
           r->GatewayAddress[0], r->GatewayAddress[1],
           r->GatewayAddress[2], r->GatewayAddress[3]);
    dprint("RTR=0x%04X  RCR=%u  SIR=0x%02X  SIMR=0x%02X\r\n",
           r->RetryTime, r->RetryCount, r->SocketInterrupt, r->SocketInterruptMask);
}

void DumpSocket(const tSocketRegs *s) {
    dprint("Sn_MR=0x%02X  Sn_CR=0x%02X  Sn_IR=0x%02X  Sn_SR=0x%02X  PORT=%u\r\n",
           s->Mode, s->Command, s->Interrupt, s->Status, s->SourcePort);
    dprint("PEER=%u.%u.%u.%u:%u  MSS=%u\r\n",
           s->DestinationIP_Address[0], s->DestinationIP_Address[1],
           s->DestinationIP_Address[2], s->DestinationIP_Address[3],
           s->DestinationPort, s->MaximumSegmentSize);
    dprint("BUFSZ RX=%uKB TX=%uKB | TX_FSR=0x%04X TX_WR=0x%04X | RX_RSR=0x%04X RX_RD=0x%04X\r\n",
           s->ReceiveBufferSize, s->TransmitBufferSize,
           s->TX_FreeSize, s->TX_WritePointer,
           s->RX_ReceivedSize, s->RX_ReadPointer);
}

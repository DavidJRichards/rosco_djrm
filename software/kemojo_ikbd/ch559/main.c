typedef unsigned char *PUINT8;
typedef unsigned char __xdata *PUINT8X;
typedef const unsigned char __code *PUINT8C;
typedef unsigned char __xdata UINT8X;
typedef unsigned char __data UINT8D;

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "CH559.h"
#include "util.h"
#include "USBHost.h"
#include "uart.h"

SBIT(LED,      0x90, 6); /* P1.6: USB HID activity LED */
SBIT(CAPS_LED, 0x90, 7); /* P1.7: Caps Lock indicator LED (active-low on dev board) */

void main()
{
    unsigned char s;
    initClock();
    initUART0(115200, 1);

    /* P1.7 = Caps Lock LED output (active-high, start OFF = 0); P1.4 = open-drain /RESET (start Hi-Z) */
    PORT_CFG &= ~bP1_OC;
    P1_DIR   |= (1 << 6) | (1 << 7);
    P1_DIR   &= ~(1 << 4);
    P1       &= ~(1 << 7);
    P1       |= (1 << 4);

    /* Configure Hardware Timer 0 (Mode 1, 16-bit, Fsys/12 = 4MHz) for exact 1.000 ms ticks */
    TMOD = (TMOD & 0xF0) | 0x01;
    TH0  = 0xF0;
    TL0  = 0x60;
    TF0  = 0;
    TR0  = 1;

    resetHubDevices(0);
    resetHubDevices(1);
    initUSB_Host();

    while (1)
    {
        if (!(P4_IN & (1 << 6)))
            runBootloader();
        processUart();
        s = checkRootHubConnections();
        pollHIDdevice();

        if (TF0)
        {
            TF0 = 0;
            TH0 = 0xF0;
            TL0 = 0x60;
            tickKeyboardRepeat();
        }
    }
}


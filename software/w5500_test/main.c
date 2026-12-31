#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <machine.h>
#include "W5500.h"
#include "w5500_spi.h"
#include "w5500_tcp.h"
#include "w5500_dump.h"

static const w5500_net_cfg_t lan_cfg = {.mac = {0x48, 0x53, 0x00, 0x57, 0x55, 0x00},
                                        .ip = {192, 168, 178, 226},
                                        .mask = {255, 255, 255, 0},
                                        .gw = {192, 168, 178, 1}};

#define ECHO_PORT 23U

static void tprint(const char *fmt, ...) {
    char buf[160];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    mcPrint(buf);
}

int kmain(void) {
    tCommonRegs cregs;
    tSocketRegs sregs;
    static uint8_t io_buf[256];

    mcPrint("\r\nrosco_m68k W5500 TCP Echo Test (shared common/net driver)\r\n");
    if (!w5500_net_init(&lan_cfg)) {
        mcPrint("W5500 not detected (check OP4=SCK, OP6=MOSI, IP2=MISO, OP7=CS2, 3.3V).\r\n");
        return 1;
    }

    w5500_read_bytes(MR, COMMON_R, (uint8_t *)&cregs, sizeof(cregs));
    mcPrint("\r\n-- Common Registers --\r\n");
    DumpHex(&cregs, sizeof(cregs), 0);
    DumpCommon(&cregs);

    if (!w5500_tcp_listen(0, ECHO_PORT)) {
        mcPrint("Failed to open/listen on Socket 0.\r\n");
        return 1;
    }

    w5500_read_bytes(Sn_MR, S0_REG, (uint8_t *)&sregs, sizeof(sregs));
    mcPrint("\r\n-- Socket 0 Registers --\r\n");
    DumpHex(&sregs, sizeof(sregs), 0);
    DumpSocket(&sregs);

    tprint("\r\nListening on %u.%u.%u.%u:%u (any serial key exits)...\r\n", lan_cfg.ip[0], lan_cfg.ip[1], lan_cfg.ip[2],
           lan_cfg.ip[3], ECHO_PORT);

    uint8_t prev_sr = 0xFFU;
    while (!mcCheckInput()) {
        uint8_t sr = w5500_sock_status(0);
        if (sr != prev_sr) {
            tprint("S0_SR: 0x%02X\r\n", sr);
            prev_sr = sr;
        }
        if (sr == SOCK_CLOSED) {
            (void)w5500_tcp_listen(0, ECHO_PORT);
        } else if (sr == SOCK_ESTABLISHED) {
            uint16_t n = w5500_tcp_recv(0, io_buf, sizeof(io_buf));
            if (n > 0U) {
                tprint("RX %u bytes -> echo\r\n", n);
                (void)w5500_tcp_send(0, io_buf, n);
            }
        } else if (sr == SOCK_CLOSE_WAIT) {
            w5500_tcp_disconnect(0);
        }
        mcBusywait(1000);
    }

    if (mcCheckInput()) (void)mcInputchar();
    w5500_tcp_close(0);
    return 0;
}

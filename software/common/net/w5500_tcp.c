#include "w5500_tcp.h"
#include "W5500.h"
#include "w5500_spi.h"
#include <machine.h>

static inline uint8_t sock_reg_blk(uint8_t sock) {
    return (uint8_t)((sock << 5) | 0x08U);
}

static inline uint8_t sock_tx_blk(uint8_t sock) {
    return (uint8_t)((sock << 5) | 0x10U);
}

static inline uint8_t sock_rx_blk(uint8_t sock) {
    return (uint8_t)((sock << 5) | 0x18U);
}

static bool sock_exec(uint8_t sock, uint8_t cmd) {
    uint8_t rblk = sock_reg_blk(sock);
    w5500_write_byte(Sn_CR, rblk, cmd);
    for (uint32_t t = 0; t < 100000UL; t++) {
        if (w5500_read_byte(Sn_CR, rblk) == 0U) return true;
    }
    return false;
}

bool w5500_net_init(const w5500_net_cfg_t *cfg) {
    w5500_spi_init();
    mcBusywait(10000);

    if (w5500_read_byte(VERR, COMMON_R) != 0x04U) {
        return false;
    }

    w5500_write_byte(MR, COMMON_R, RST);
    mcBusywait(50000);

    if (cfg) {
        w5500_write_bytes(SHAR, COMMON_R, cfg->mac,  6);
        w5500_write_bytes(GAR,  COMMON_R, cfg->gw,   4);
        w5500_write_bytes(SUBR, COMMON_R, cfg->mask, 4);
        w5500_write_bytes(SIPR, COMMON_R, cfg->ip,   4);
    }
    return true;
}

uint8_t w5500_sock_status(uint8_t sock) {
    return w5500_read_byte(Sn_SR, sock_reg_blk(sock));
}

bool w5500_tcp_listen(uint8_t sock, uint16_t local_port) {
    uint8_t rblk = sock_reg_blk(sock);
    w5500_tcp_close(sock);
    w5500_write_byte(Sn_MR, rblk, MR_TCP);
    w5500_write_word(Sn_PORT, rblk, local_port);
    if (!sock_exec(sock, OPEN)) return false;
    if (w5500_read_byte(Sn_SR, rblk) != SOCK_INIT) return false;
    return sock_exec(sock, LISTEN);
}

bool w5500_tcp_connect(uint8_t sock, const uint8_t dest_ip[4], uint16_t dest_port, uint16_t local_port) {
    uint8_t rblk = sock_reg_blk(sock);
    w5500_tcp_close(sock);
    w5500_write_byte(Sn_MR, rblk, MR_TCP);
    w5500_write_word(Sn_PORT, rblk, local_port);
    w5500_write_bytes(Sn_DIPR, rblk, dest_ip, 4);
    w5500_write_word(Sn_DPORTR, rblk, dest_port);
    if (!sock_exec(sock, OPEN)) return false;
    if (w5500_read_byte(Sn_SR, rblk) != SOCK_INIT) return false;
    return sock_exec(sock, CONNECT);
}

bool w5500_tcp_is_established(uint8_t sock) {
    uint8_t sr = w5500_sock_status(sock);
    if (sr == SOCK_CLOSE_WAIT) {
        (void)sock_exec(sock, DISCON);
        return false;
    }
    return (sr == SOCK_ESTABLISHED);
}

uint16_t w5500_tcp_rx_avail(uint8_t sock) {
    uint8_t rblk = sock_reg_blk(sock);
    uint16_t s1 = w5500_read_word(Sn_RX_RSR, rblk);
    uint16_t s2 = w5500_read_word(Sn_RX_RSR, rblk);
    return (s1 < s2) ? s1 : s2;
}

uint16_t w5500_tcp_recv(uint8_t sock, uint8_t *buf, uint16_t max_len) {
    if (!buf || max_len == 0U) return 0U;
    uint16_t avail = w5500_tcp_rx_avail(sock);
    if (avail == 0U) return 0U;
    if (avail > max_len) avail = max_len;

    uint8_t rblk = sock_reg_blk(sock);
    uint16_t rd = w5500_read_word(Sn_RX_RD, rblk);
    w5500_read_bytes(rd, sock_rx_blk(sock), buf, avail);
    w5500_write_word(Sn_RX_RD, rblk, (uint16_t)(rd + avail));
    (void)sock_exec(sock, RECV);
    return avail;
}

bool w5500_tcp_send(uint8_t sock, const uint8_t *buf, uint16_t len) {
    if (!buf || len == 0U) return true;
    uint8_t rblk = sock_reg_blk(sock);
    uint32_t t = 0;
    while (w5500_read_word(Sn_TX_FSR, rblk) < len) {
        if (w5500_sock_status(sock) != SOCK_ESTABLISHED) return false;
        if (++t > 100000UL) return false;
    }
    uint16_t wr = w5500_read_word(Sn_TX_WR, rblk);
    w5500_write_bytes(wr, sock_tx_blk(sock), buf, len);
    w5500_write_word(Sn_TX_WR, rblk, (uint16_t)(wr + len));
    return sock_exec(sock, SEND);
}

void w5500_tcp_disconnect(uint8_t sock) {
    (void)sock_exec(sock, DISCON);
}

void w5500_tcp_close(uint8_t sock) {
    (void)sock_exec(sock, CLOSE);
}

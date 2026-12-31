#ifndef W5500_TCP_H
#define W5500_TCP_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint8_t mac[6];
    uint8_t ip[4];
    uint8_t mask[4];
    uint8_t gw[4];
} w5500_net_cfg_t;

/* Initialize DUART SPI (OP4/OP6/IP2/OP7 CS2), verify VERR==0x04, soft-reset W5500, and apply LAN config */
bool w5500_net_init(const w5500_net_cfg_t *cfg);

/* Socket 0..7 helpers */
uint8_t  w5500_sock_status(uint8_t sock);
bool     w5500_tcp_listen(uint8_t sock, uint16_t local_port);
bool     w5500_tcp_connect(uint8_t sock, const uint8_t dest_ip[4], uint16_t dest_port, uint16_t local_port);
bool     w5500_tcp_is_established(uint8_t sock);
uint16_t w5500_tcp_rx_avail(uint8_t sock);
uint16_t w5500_tcp_recv(uint8_t sock, uint8_t *buf, uint16_t max_len);
bool     w5500_tcp_send(uint8_t sock, const uint8_t *buf, uint16_t len);
void     w5500_tcp_disconnect(uint8_t sock);
void     w5500_tcp_close(uint8_t sock);

#endif /* W5500_TCP_H */

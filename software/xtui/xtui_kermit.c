#include "xtui_kermit.h"
#include "xtui.h"
#include <stdio.h>
#include <stddef.h>
#include <string.h>
#include <ctype.h>
#include <machine.h>
#include <sdfat.h>
#include "cdefs.h"
#include "kermit.h"
#include "w5500_tcp.h"

#define KERMIT_TCP_SOCK 0U

static const w5500_net_cfg_t default_lan_cfg = {.mac = {0x48, 0x53, 0x00, 0x57, 0x55, 0x00},
                                                .ip = {192, 168, 178, 226},
                                                .mask = {255, 255, 255, 0},
                                                .gw = {192, 168, 178, 1}};

static xtui_kermit_xport_t kermit_xport = XTUI_KERMIT_XPORT_SERIAL;
static bool w5500_inited = false;
static uint16_t tcp_local_port = 41000U;

static uint8_t tcp_rx_ring[1024];
static uint16_t tcp_rx_head = 0U;
static uint16_t tcp_rx_tail = 0U;

static uint8_t tcp_tx_buf[512];
static uint16_t tcp_tx_len = 0U;

static void tcp_tx_flush(void) {
    if (tcp_tx_len > 0U) {
        (void)w5500_tcp_send(KERMIT_TCP_SOCK, tcp_tx_buf, tcp_tx_len);
        tcp_tx_len = 0U;
    }
}

static bool parse_ipv4_port(const char *s, uint8_t out_ip[4], uint16_t *out_port) {
    uint32_t oct[4] = {0, 0, 0, 0};
    int idx = 0;
    while (*s && idx < 4) {
        if (*s < '0' || *s > '9') return false;
        uint32_t v = 0;
        while (*s >= '0' && *s <= '9') {
            v = v * 10U + (uint32_t)(*s++ - '0');
        }
        if (v > 255U) return false;
        oct[idx++] = v;
        if (idx < 4) {
            if (*s != '.') return false;
            s++;
        }
    }
    if (idx != 4) return false;
    for (int i = 0; i < 4; i++)
        out_ip[i] = (uint8_t)oct[i];

    uint16_t port = 1649U; /* Default Kermit TCP port */
    if (*s == ':') {
        s++;
        if (*s < '0' || *s > '9') return false;
        uint32_t p = 0;
        while (*s >= '0' && *s <= '9')
            p = p * 10U + (uint32_t)(*s++ - '0');
        if (p == 0U || p > 65535U) return false;
        port = (uint16_t)p;
    }
    if (*s != '\0') return false;
    *out_port = port;
    return true;
}

void xtui_kermit_set_transport(xtui_kermit_xport_t mode) {
    kermit_xport = mode;
}

xtui_kermit_xport_t xtui_kermit_get_transport(void) {
    return kermit_xport;
}

bool xtui_kermit_tcp_connect(const char *host_port) {
    uint8_t dest_ip[4];
    uint16_t dest_port = 1649U;
    if (!parse_ipv4_port(host_port, dest_ip, &dest_port)) return false;

    if (!w5500_inited) {
        if (!w5500_net_init(&default_lan_cfg)) return false;
        w5500_inited = true;
    }

    tcp_rx_head = 0U;
    tcp_rx_tail = 0U;
    tcp_tx_len = 0U;

    if (++tcp_local_port > 60000U) tcp_local_port = 41000U;
    if (!w5500_tcp_connect(KERMIT_TCP_SOCK, dest_ip, dest_port, tcp_local_port)) return false;

    for (uint32_t t = 0; t < 250000UL; t++) {
        if (w5500_tcp_is_established(KERMIT_TCP_SOCK)) {
            kermit_xport = XTUI_KERMIT_XPORT_TCP;
            return true;
        }
        if (w5500_sock_status(KERMIT_TCP_SOCK) == 0x00U) break; /* SOCK_CLOSED */
        mcBusywait(10);
    }
    w5500_tcp_close(KERMIT_TCP_SOCK);
    return false;
}

void xtui_kermit_tcp_close(void) {
    tcp_tx_flush();
    w5500_tcp_disconnect(KERMIT_TCP_SOCK);
    mcBusywait(20000);
    w5500_tcp_close(KERMIT_TCP_SOCK);
    kermit_xport = XTUI_KERMIT_XPORT_SERIAL;
}

extern uint32_t read_by_cluster(uint32_t cluster, uint32_t file_size, uint8_t *dst, uint32_t max_bytes);

#define DUART_SRA_REG ((volatile uint8_t *)0x00F00003UL)
#define DUART_RBA_REG ((volatile uint8_t *)0x00F00007UL)
#define DUART_TBA_REG ((volatile uint8_t *)0x00F00007UL)
#define DUART_SRB_REG ((volatile uint8_t *)0x00F00013UL)
#define DUART_RHRB_REG ((volatile uint8_t *)0x00F00017UL)

/* 1 MB mark: safely above xtui _bss_end (0x0006D0E0) & 0x00080000, well below %sp (0x004FF990) */
#define KERMIT_STAGE_ADDR XTUI_STAGE_ADDR
#define KERMIT_MAX_BYTES XTUI_STAGE_MAX_BYTES

static UCHAR o_buf[OBUFLEN + 8];
static UCHAR i_buf[OBUFLEN + 8];
static struct k_data k;
static struct k_response response;

static uint8_t *rx_start_ptr;
static uint8_t *rx_cur_ptr;
static bool rx_aborted;
static uint8_t prev_ikbd_b;

static uint32_t prog_bytes;
static uint32_t prog_next_tick;
static uint8_t prog_dots;
static char prog_label[24];

static void draw_kermit_banner(const char *title, const char *line1, const char *line2) {
    int w = 44, h = 7;
    int x = ((int)xtui_cols() - w) / 2;
    int y = ((int)xtui_rows() - h) / 2;
    uint8_t attr = XTUI_ATTR(XTUI_COL_WHITE, XTUI_COL_BLUE);
    xtui_fill_rect(x, y, w, h, ' ', attr);
    xtui_draw_box(x, y, w, h, true, title, attr);
    if (line1) xtui_puts_clipped(x + 2, y + 2, w - 4, line1, attr);
    if (line2) xtui_puts_clipped(x + 2, y + 3, w - 4, line2, attr);
    xtui_puts_clipped(x + 2, y + 4, w - 4, "", XTUI_ATTR(XTUI_COL_YELLOW, XTUI_COL_BLUE));
    xtui_refresh();
}

static void reset_progress(const char *label) {
    prog_bytes = 0;
    prog_next_tick = 4096UL;
    prog_dots = 0;
    strncpy(prog_label, label, sizeof(prog_label) - 1);
    prog_label[sizeof(prog_label) - 1] = '\0';
}

static void update_progress(uint32_t add_bytes) {
    prog_bytes += add_bytes;
    if (prog_bytes < prog_next_tick) return;

    while (prog_bytes >= prog_next_tick) {
        prog_next_tick += 4096UL;
        if (prog_dots < 28U) prog_dots++;
    }

    int w = 44, h = 7;
    int x = ((int)xtui_cols() - w) / 2;
    int y = ((int)xtui_rows() - h) / 2;

    char bar[44];
    int pos = snprintf(bar, sizeof(bar), "%s %3luK ", prog_label, (unsigned long)(prog_bytes >> 10));
    for (uint8_t d = 0; d < prog_dots && pos < (w - 4); d++) {
        bar[pos++] = '.';
    }
    bar[pos] = '\0';

    xtui_puts_clipped(x + 2, y + 4, w - 4, bar, XTUI_ATTR(XTUI_COL_CYAN, XTUI_COL_BLACK));
    xtui_refresh();
}

static void kermit_drain_input(void) {
    if (kermit_xport == XTUI_KERMIT_XPORT_TCP) {
        tcp_rx_head = tcp_rx_tail = 0U;
        uint8_t dump[128];
        while (w5500_tcp_recv(KERMIT_TCP_SOCK, dump, sizeof(dump)) > 0U) {
        }
        return;
    }
}

static int duart_rx_byte(void) {
    if (kermit_xport == XTUI_KERMIT_XPORT_TCP) {
        while (tcp_rx_tail == tcp_rx_head) {
            if ((*DUART_SRB_REG & 0x01U) != 0) {
                uint8_t b = *DUART_RHRB_REG;
                if (prev_ikbd_b == 0xF6U && b == 0x01U) {
                    rx_aborted = true;
                    return -1;
                }
                prev_ikbd_b = b;
            }
            if (!w5500_tcp_is_established(KERMIT_TCP_SOCK) && w5500_tcp_rx_avail(KERMIT_TCP_SOCK) == 0U) {
                return -1;
            }
            uint16_t n = w5500_tcp_recv(KERMIT_TCP_SOCK, tcp_rx_ring, sizeof(tcp_rx_ring));
            if (n > 0U) {
                tcp_rx_tail = 0U;
                tcp_rx_head = n;
                break;
            }
            mcBusywait(200);
        }
        return (int)tcp_rx_ring[tcp_rx_tail++];
    }

    while ((*DUART_SRA_REG & 0x01U) == 0) {
        if ((*DUART_SRB_REG & 0x01U) != 0) {
            uint8_t b = *DUART_RHRB_REG;
            if (prev_ikbd_b == 0xF6U && b == 0x01U) {
                rx_aborted = true;
                return -1;
            }
            prev_ikbd_b = b;
        }
    }
    return (int)(*DUART_RBA_REG);
}

static void duart_tx_byte(uint8_t ch) {
    if (kermit_xport == XTUI_KERMIT_XPORT_TCP) {
        if (tcp_tx_len < sizeof(tcp_tx_buf)) tcp_tx_buf[tcp_tx_len++] = ch;
        if (ch == 0x0DU || tcp_tx_len >= sizeof(tcp_tx_buf)) tcp_tx_flush();
        return;
    }
    while ((*DUART_SRA_REG & 0x04U) == 0) {
    }
    *DUART_TBA_REG = ch;
}

static int inchk(struct k_data *kd) {
    (void)kd;
    return -1;
}

static int readpkt(struct k_data *kd, UCHAR *p, int len) {
    (void)len;
    int x, n = 0;
    short flag = 0;
    UCHAR c;

    while (1) {
        x = duart_rx_byte();
        if (x < 0) return -1;

        c = (kd->parity) ? (UCHAR)(x & 0x7f) : (UCHAR)(x & 0xff);
        if (!flag && c != kd->r_soh) continue;

        if (c == kd->r_soh) {
            flag = 1;
            continue;
        } else if (c == kd->r_eom || c == '\012') {
            return n;
        } else {
            if (n++ > kd->r_maxlen) return 0;
            *p++ = (UCHAR)(x & 0xff);
        }
    }
}

static int tx_data(struct k_data *kd, UCHAR *p, int n) {
    (void)kd;
    for (int i = 0; i < n; i++)
        duart_tx_byte(*p++);
    return X_OK;
}

static int openfile(struct k_data *kd, UCHAR *s, int mode) {
    (void)kd;
    (void)s;
    (void)mode;
    return X_OK;
}

static ULONG fileinfo(struct k_data *kd, UCHAR *filename, UCHAR *buf, int buflen, short *type, short mode) {
    (void)kd;
    (void)filename;
    (void)buflen;
    (void)mode;
    buf[0] = 0;
    *type = 1;
    return X_OK;
}

static int readfile(struct k_data *kd) {
    (void)kd;
    return -1;
}

static int writefile(struct k_data *kd, UCHAR *s, int n) {
    (void)kd;
    if ((uint32_t)(rx_cur_ptr - rx_start_ptr) + (uint32_t)n > KERMIT_MAX_BYTES) return X_ERROR;
    memcpy(rx_cur_ptr, s, (size_t)n);
    rx_cur_ptr += n;
    update_progress((uint32_t)n);
    return X_OK;
}

static int closefile(struct k_data *kd, UCHAR c, int mode) {
    (void)kd;
    (void)c;
    (void)mode;
    return X_OK;
}

static uint32_t kermit_receive(uint32_t dest_addr, char *filename_out, uint32_t max_name_len) {
    int status, rx_len;
    uint8_t *inbuf;
    short r_slot;

    rx_start_ptr = (uint8_t *)(uintptr_t)dest_addr;
    rx_cur_ptr = rx_start_ptr;
    if (filename_out && max_name_len > 0) filename_out[0] = '\0';

    rx_aborted = false;
    prev_ikbd_b = 0;
    reset_progress("RX");

    memset(&k, 0, sizeof(k));
    memset(&response, 0, sizeof(response));

    k.xfermode = 1;
    k.remote = 1;
    k.binary = 1;
    k.parity = 0;
    k.bct = 3;
    k.ikeep = 1;

    k.zinbuf = i_buf;
    k.zinlen = OBUFLEN;
    k.obuf = o_buf;
    k.obuflen = OBUFLEN;

    k.rxd = readpkt;
    k.txd = tx_data;
    k.ixd = inchk;
    k.openf = openfile;
    k.finfo = fileinfo;
    k.readf = readfile;
    k.writef = writefile;
    k.closef = closefile;

    mcBusywait(100000);
    status = kermit(K_INIT, &k, 0, 0, "", &response);
    if (status != X_OK) return 0;

    while (status != X_DONE) {
        inbuf = getrslot(&k, &r_slot);
        rx_len = k.rxd(&k, inbuf, P_PKTLEN);

        if (rx_len < 1) {
            freerslot(&k, r_slot);
            if (rx_len < 0) return 0;
        }

        status = kermit(K_RUN, &k, r_slot, rx_len, "", &response);
        if (status == X_ERROR) return 0;
    }

    if (filename_out && max_name_len > 1 && response.filename[0] != '\0') {
        strncpy(filename_out, (const char *)response.filename, max_name_len - 1);
        filename_out[max_name_len - 1] = '\0';
    }

    return (uint32_t)(rx_cur_ptr - rx_start_ptr);
}

bool xtui_kermit_get(const char *target_dir) {
    kermit_xport = XTUI_KERMIT_XPORT_SERIAL;
    draw_kermit_banner("E-Kermit Receive", "Send file from host now (115200 8N1)...", "Press [Esc] on IKBD to abort");
    kermit_drain_input();

    static char fname[64];
    uint32_t bytes = kermit_receive(KERMIT_STAGE_ADDR, fname, sizeof(fname));
    if (bytes == 0 || fname[0] == '\0') {
        xtui_message_box("Kermit Receive", rx_aborted ? "Transfer aborted." : "Transfer failed or empty.", "");
        return false;
    }

    const char *base_name = fname;
    for (const char *p = fname; *p; p++) {
        if (*p == '/' || *p == '\\') base_name = p + 1;
    }

    char clean_name[64];
    int cn = 0;
    for (int i = 0; base_name[i] != '\0' && cn < 63; i++) {
        char c = base_name[i];
        if (c == '~' || c == ' ') continue;
        clean_name[cn++] = c;
    }
    clean_name[cn] = '\0';

    static char dst_path[160];
    static char info[64];
    if (strcmp(target_dir, "/") == 0)
        snprintf(dst_path, sizeof(dst_path), "/%s", clean_name);
    else
        snprintf(dst_path, sizeof(dst_path), "%s/%s", target_dir, clean_name);

    snprintf(info, sizeof(info), "Saving %lu bytes to SD card...", (unsigned long)bytes);
    draw_kermit_banner("E-Kermit Save", info, dst_path);

    /* Remove existing target first, then write in a single fast fl_fwrite() pass */
    (void)fl_remove(dst_path);
    if (dst_path[0] == '/') (void)fl_remove(dst_path + 1);

    FILE *fdest = fl_fopen(dst_path, "wb");
    if (!fdest && dst_path[0] == '/') fdest = fl_fopen(dst_path + 1, "wb");
    if (!fdest) {
        xtui_message_box("Kermit Save Error", "Cannot open SD file for write:", dst_path);
        return false;
    }

    reset_progress("SD");
    const uint8_t *src = (const uint8_t *)KERMIT_STAGE_ADDR;
    uint32_t final_written = 0;
    while (final_written < bytes) {
        uint32_t chunk = bytes - final_written;
        if (chunk > 8192U) chunk = 8192U;
        int w = fl_fwrite(src + final_written, 1, (int)chunk, fdest);
        if (w <= 0) break;
        final_written += (uint32_t)w;
        update_progress((uint32_t)w);
    }
    fl_fclose(fdest);

    snprintf(info, sizeof(info), "Saved %lu bytes:", (unsigned long)final_written);
    xtui_message_box("Kermit Receive OK", info, dst_path);
    return (final_written == bytes);
}

static uint8_t *tx_cur_ptr;
static uint32_t tx_rem_bytes;

static int tx_readfile(struct k_data *kd) {
    if (tx_rem_bytes == 0) return -1;
    uint32_t chunk = (tx_rem_bytes > (uint32_t)kd->zinlen) ? (uint32_t)kd->zinlen : tx_rem_bytes;
    memcpy(kd->zinbuf, tx_cur_ptr, chunk);
    tx_cur_ptr += chunk;
    tx_rem_bytes -= chunk;
    update_progress(chunk);
    kd->zinptr = kd->zinbuf;
    kd->zincnt = (int)chunk - 1;
    return (int)(*kd->zinptr++) & 0xFF;
}

static ULONG tx_fileinfo(struct k_data *kd, UCHAR *filename, UCHAR *buf, int buflen, short *type, short mode) {
    (void)kd;
    (void)filename;
    (void)buflen;
    (void)mode;
    buf[0] = 0;
    *type = 1;
    return (ULONG)tx_rem_bytes;
}

extern uint32_t read_by_cluster(uint32_t cluster, uint32_t file_size, uint8_t *dst, uint32_t max_bytes);

extern uint32_t read_by_cluster(uint32_t cluster, uint32_t file_size, uint8_t *dst, uint32_t max_bytes);

bool xtui_kermit_send(const char *full_path, const char *short_name, uint32_t cluster, uint32_t file_size) {
    kermit_xport = XTUI_KERMIT_XPORT_SERIAL;
    kermit_drain_input();
    draw_kermit_banner("E-Kermit Send", "Reading file from SD card...", short_name);

    uint8_t *stage = (uint8_t *)KERMIT_STAGE_ADDR;
    int n = 0;
    FILE *fin = fl_fopen(full_path, "rb");
    if (!fin && full_path[0] == '/') fin = fl_fopen(full_path + 1, "rb");
    if (fin) {
        n = fl_fread(stage, 1, KERMIT_MAX_BYTES, fin);
        fl_fclose(fin);
    } else if (file_size > 0 && cluster != 0) {
        n = (int)read_by_cluster(cluster, file_size, stage, KERMIT_MAX_BYTES);
    } else {
        xtui_message_box("Kermit Send Error", "Cannot open source file:", full_path);
        return false;
    }

    if (n <= 0) {
        xtui_message_box("Kermit Send Error", "Empty or unreadable file:", full_path);
        return false;
    }

    tx_cur_ptr = stage;
    tx_rem_bytes = (uint32_t)n;
    rx_aborted = false;
    prev_ikbd_b = 0;
    reset_progress("TX");

    draw_kermit_banner("E-Kermit Send", "Start Kermit receiver on host now...", short_name);
    kermit_drain_input();

    const char *base_name = short_name;
    for (const char *p = short_name; *p; p++) {
        if (*p == '/' || *p == '\\') base_name = p + 1;
    }

    memset(&k, 0, sizeof(k));
    memset(&response, 0, sizeof(response));

    k.xfermode = 1;
    k.remote = 0;
    k.binary = 1;
    k.parity = 0;
    k.bct = 3;
    k.ikeep = 1;

    k.zinbuf = i_buf;
    k.zinlen = OBUFLEN;
    k.obuf = o_buf;
    k.obuflen = OBUFLEN;

    k.rxd = readpkt;
    k.txd = tx_data;
    k.ixd = inchk;
    k.openf = openfile;
    k.finfo = tx_fileinfo;
    k.readf = tx_readfile;
    k.writef = writefile;
    k.closef = closefile;

    UCHAR *flist[2];
    static UCHAR fname_buf[64];
    strncpy((char *)fname_buf, base_name, sizeof(fname_buf) - 1);
    fname_buf[sizeof(fname_buf) - 1] = '\0';
    flist[0] = fname_buf;
    flist[1] = (UCHAR *)0;
    k.filelist = flist;

    int status = kermit(K_INIT, &k, 0, 0, "", &response);
    if (status == X_OK) status = kermit(K_SEND, &k, 0, 0, "", &response);
    if (status != X_OK) {
        xtui_message_box("Kermit Send Error", "Kermit K_SEND init failed.", "");
        return false;
    }

    short r_slot = 0;
    while (status != X_DONE) {
        uint8_t *inbuf = getrslot(&k, &r_slot);
        if (!inbuf) {
            xtui_message_box("Kermit Send Error", "No receive slot available.", "");
            return false;
        }
        int rx_len = k.rxd(&k, inbuf, P_PKTLEN);
        if (rx_len < 1) {
            freerslot(&k, r_slot);
            if (rx_len < 0 || rx_aborted) {
                xtui_message_box("Kermit Send", "Transfer aborted.", "");
                return false;
            }
        }
        status = kermit(K_RUN, &k, r_slot, rx_len, "", &response);
        if (status == X_ERROR) {
            xtui_message_box("Kermit Send Error", "Protocol error during send.", "");
            return false;
        }
    }

    static char info[64];
    snprintf(info, sizeof(info), "Sent %d bytes:", n);
    xtui_message_box("Kermit Send OK", info, short_name);
    return true;
}

void cmd_rx(char *args, bool save_to_sd) {
    (void)args;
    if (save_to_sd) {
        (void)xtui_kermit_get("/");
    } else {
        static char fname[64];
        uint32_t bytes = kermit_receive(XTUI_STAGE_ADDR, fname, sizeof(fname));
        printf("Received %lu bytes (%s) to 0x%08lX\r\n", (unsigned long)bytes, fname[0] ? fname : "unknown",
               (unsigned long)XTUI_STAGE_ADDR);
    }
}

/* ----------------------------------------------------------------------------
 * Kermit Server-Mode Client (REMOTE CWD / REMOTE DIR / GET / FINISH)
 * ---------------------------------------------------------------------------- */
#define K_TOCHAR(x) ((uint8_t)(((x) + 32) & 0x7F))
#define K_UNCHAR(c) ((int)(((c) - 32) & 0x7F))

static void ksrv_send_pkt(uint8_t seq, char type, const uint8_t *data, int dlen) {
    int len = dlen + 3; /* seq + type + data + 1-byte chk */
    uint8_t lch = K_TOCHAR(len);
    uint8_t sch = K_TOCHAR(seq);
    uint32_t sum = (uint32_t)lch + (uint32_t)sch + (uint8_t)type;

    duart_tx_byte(0x01U);
    duart_tx_byte(lch);
    duart_tx_byte(sch);
    duart_tx_byte((uint8_t)type);
    for (int i = 0; i < dlen; i++) {
        sum += data[i];
        duart_tx_byte(data[i]);
    }
    uint8_t chk = K_TOCHAR((sum + ((sum & 0xC0U) >> 6)) & 0x3FU);
    duart_tx_byte(chk);
    duart_tx_byte(0x0DU);
}

static int ksrv_recv_pkt(uint8_t *out_seq, char *out_type, uint8_t *out_data, int max_data) {
    rx_aborted = false;
    prev_ikbd_b = 0;

    int x;
    while (true) {
        x = duart_rx_byte();
        if (x < 0) return -1;
        if ((x & 0x7F) == 0x01) break;
    }

    int lch = duart_rx_byte();
    int sch = duart_rx_byte();
    int tch = duart_rx_byte();
    if (lch < 0 || sch < 0 || tch < 0) return -1;

    int plen = K_UNCHAR(lch);
    *out_seq = (uint8_t)K_UNCHAR(sch);
    *out_type = (char)(tch & 0x7F);

    int dlen = 0;
    if (plen == 0) {
        /* Extended-length Kermit packet: 2-byte length + 1-byte header checksum */
        int hi = duart_rx_byte();
        int lo = duart_rx_byte();
        int hc = duart_rx_byte();
        if (hi < 0 || lo < 0 || hc < 0) return -1;
        int ext_total = K_UNCHAR(hi) * 95 + K_UNCHAR(lo);
        dlen = ext_total - 1; /* subtract 1-byte data checksum */
    } else {
        dlen = plen - 3; /* subtract seq, type, and 1-byte checksum */
    }
    if (dlen < 0) dlen = 0;

    int stored = 0;
    for (int i = 0; i < dlen; i++) {
        int b = duart_rx_byte();
        if (b < 0) return -1;
        if (stored < max_data) out_data[stored++] = (uint8_t)b;
    }
    /* Consume trailing checksum + CR */
    while (true) {
        int b = duart_rx_byte();
        if (b < 0) return -1;
        if ((b & 0x7F) == 0x0D || (b & 0x7F) == 0x0A) break;
    }
    if (stored < max_data) out_data[stored] = '\0';
    return stored;
}

static int ksrv_decode_kermit_text(const uint8_t *src, int slen, char *dst, int max_dst) {
    int di = 0;
    for (int i = 0; i < slen && di + 1 < max_dst; i++) {
        uint8_t c = src[i];
        if (c == '~' && i + 2 < slen) {
            /* Kermit repeat prefix: '~' + tochar(count) + repeated_byte */
            int rpt = K_UNCHAR(src[i + 1]);
            uint8_t rc = src[i + 2];
            i += 2;
            if (rc == '#' && i + 1 < slen) {
                uint8_t n = src[++i];
                rc = (n == '#' || n == '~') ? n : (uint8_t)(n ^ 0x40U);
            }
            if (rpt < 1) rpt = 1;
            while (rpt-- > 0 && di + 1 < max_dst) {
                if (rc != 0U) dst[di++] = (char)rc;
            }
        } else if (c == '#' && i + 1 < slen) {
            uint8_t n = src[++i];
            if (n == '#' || n == '~') {
                dst[di++] = (char)n;
            } else {
                uint8_t ctrl = (uint8_t)(n ^ 0x40U);
                if (ctrl != 0U) dst[di++] = (char)ctrl;
            }
        } else if (c != 0U) {
            dst[di++] = (char)c;
        }
    }
    dst[di] = '\0';
    return di;
}

bool xtui_kermit_remote_cwd(const char *subdir, char *out_cwd, int max_cwd) {
    if (out_cwd && max_cwd > 0) out_cwd[0] = '\0';
    if (!subdir || subdir[0] == '\0') return true;
    kermit_drain_input();

    int slen = (int)strlen(subdir);
    if (slen > 90) slen = 90;

    uint8_t payload[100];
    payload[0] = 'C';
    payload[1] = K_TOCHAR(slen);
    memcpy(payload + 2, subdir, (size_t)slen);

    ksrv_send_pkt(0, 'G', payload, slen + 2);

    uint8_t seq = 0;
    char rtype = 0;
    static uint8_t rbuf[512];
    int pos = 0;

    while (true) {
        int n = ksrv_recv_pkt(&seq, &rtype, rbuf, sizeof(rbuf) - 1);
        if (n < 0) return false;

        if (rtype == 'Y') {
            if (n > 0 && out_cwd && max_cwd > 1) {
                int dec = ksrv_decode_kermit_text(rbuf, n, out_cwd, max_cwd);
                while (dec > 0 && (out_cwd[dec - 1] == '\r' || out_cwd[dec - 1] == '\n' || out_cwd[dec - 1] == ' ')) {
                    out_cwd[--dec] = '\0';
                }
            }
            return true;
        }
        if (rtype == 'E') return false;

        if (rtype == 'S') {
            static const uint8_t spar_ack[] = {'p', '*', ' ', '@', '-', '#', '&', '1', '~', ' ', '!'};
            ksrv_send_pkt(seq, 'Y', spar_ack, (int)sizeof(spar_ack));
            continue;
        }

        ksrv_send_pkt(seq, 'Y', (const uint8_t *)0, 0);
        if ((rtype == 'X' || rtype == 'D') && n > 0 && out_cwd && pos + 1 < max_cwd) {
            int dec = ksrv_decode_kermit_text(rbuf, n, out_cwd + pos, max_cwd - pos);
            pos += dec;
        }
        if (rtype == 'B') break;
    }

    if (out_cwd) {
        while (pos > 0 && (out_cwd[pos - 1] == '\r' || out_cwd[pos - 1] == '\n' || out_cwd[pos - 1] == ' ')) {
            out_cwd[--pos] = '\0';
        }
    }
    return true;
}

bool xtui_kermit_remote_pwd(char *out_cwd, int max_cwd) {
    if (!out_cwd || max_cwd <= 1) return false;
    out_cwd[0] = '\0';
    kermit_drain_input();

    uint8_t cmd = 'P'; /* 'G' Generic Cmd: 'P' = REMOTE PWD */
    ksrv_send_pkt(0, 'G', &cmd, 1);

    uint8_t seq = 0;
    char rtype = 0;
    static uint8_t rbuf[512];
    int pos = 0;

    while (true) {
        int n = ksrv_recv_pkt(&seq, &rtype, rbuf, sizeof(rbuf) - 1);
        if (n < 0) return false;
        if (rtype == 'E') return false;

        if (rtype == 'S') {
            static const uint8_t spar_ack[] = {'~', '*', ' ', '@', '-', '#', '&', '1', '~', ' '};
            ksrv_send_pkt(seq, 'Y', spar_ack, (int)sizeof(spar_ack));
            continue;
        }

        ksrv_send_pkt(seq, 'Y', (const uint8_t *)0, 0);
        if (rtype == 'D' && n > 0 && pos + 1 < max_cwd) {
            int dec = ksrv_decode_kermit_text(rbuf, n, out_cwd + pos, max_cwd - pos);
            pos += dec;
        }
        if (rtype == 'B') break;
    }

    while (pos > 0 && (out_cwd[pos - 1] == '\r' || out_cwd[pos - 1] == '\n' || out_cwd[pos - 1] == ' ')) {
        out_cwd[--pos] = '\0';
    }
    return (pos > 0);
}

static void parse_ls_line(const char *line, xtui_remote_entry_t *out, bool *valid) {
    *valid = false;
    while (*line == ' ')
        line++;
    if (*line == '\0' || strncmp(line, "total ", 6) == 0) return;

    if ((line[0] == 'd' || line[0] == '-' || line[0] == 'l') && (line[1] == 'r' || line[1] == '-') &&
        strlen(line) > 20) {
        bool is_d = (line[0] == 'd');
        bool is_l = (line[0] == 'l');

        /* Field 0: permissions */
        const char *p = line;
        while (*p && *p != ' ')
            p++;
        while (*p == ' ')
            p++;

        /* Field 1: either numeric size (C-Kermit 5-field format) or link count (Unix 9-field ls -l) */
        uint32_t num1 = 0;
        while (*p >= '0' && *p <= '9') {
            num1 = num1 * 10U + (uint32_t)(*p - '0');
            p++;
        }
        while (*p == ' ')
            p++;

        uint32_t fsize = num1;
        /* Check if next token is YYYY-MM-DD (C-Kermit format: perms size YYYY-MM-DD HH:MM:SS name) */
        if (p[0] >= '0' && p[0] <= '9' && p[4] == '-' && p[7] == '-') {
            /* Skip YYYY-MM-DD and HH:MM:SS */
            while (*p && *p != ' ')
                p++;
            while (*p == ' ')
                p++;
            while (*p && *p != ' ')
                p++;
            while (*p == ' ')
                p++;
        } else {
            /* Standard Unix 9-field ls -l: skip owner, group, size, month, day, time/year */
            int skip = 0;
            while (*p && skip < 6) {
                if (skip == 2) {
                    fsize = 0;
                    const char *sp = p;
                    while (*sp >= '0' && *sp <= '9') {
                        fsize = fsize * 10U + (uint32_t)(*sp - '0');
                        sp++;
                    }
                }
                while (*p && *p != ' ')
                    p++;
                while (*p == ' ')
                    p++;
                skip++;
            }
        }

        if (*p == '\0' || strcmp(p, ".") == 0 || strcmp(p, "..") == 0) return;

        strncpy(out->name, p, sizeof(out->name) - 1);
        out->name[sizeof(out->name) - 1] = '\0';

        /* Strip " -> symlink_target" if present */
        char *arrow = (char *)0;
        for (char *s = out->name; s[0] && s[1] && s[2] && s[3]; s++) {
            if (s[0] == ' ' && s[1] == '-' && s[2] == '>' && s[3] == ' ') {
                arrow = s;
                break;
            }
        }
        if (arrow) {
            if (is_l) {
                /* Treat symlinks to directories (or with no extension) cleanly */
                const char *tgt = arrow + 4;
                if (tgt[0] != '\0' && tgt[strlen(tgt) - 1] == '/') is_d = true;
            }
            *arrow = '\0';
        }

        size_t nlen = strlen(out->name);
        while (nlen > 0 && (out->name[nlen - 1] == '\r' || out->name[nlen - 1] == '\n' || out->name[nlen - 1] == ' ' ||
                            out->name[nlen - 1] == '/')) {
            if (out->name[nlen - 1] == '/') is_d = true;
            out->name[--nlen] = '\0';
        }
        if (out->name[0] == '\0' || strcmp(out->name, ".") == 0 || strcmp(out->name, "..") == 0) return;

        out->size = is_d ? 0 : fsize;
        out->is_dir = is_d;
        *valid = true;
    }
}

int xtui_kermit_remote_dir(xtui_remote_entry_t *entries, int max_entries) {
    if (!entries || max_entries <= 0) return -1;

    int count = 0;
    strcpy(entries[count].name, "..");
    entries[count].size = 0;
    entries[count].is_dir = true;
    count++;

    kermit_drain_input();

    static const uint8_t dir_cmd[3] = {'D', '!', '.'}; /* 'C' Generic Cmd: 'D' + tochar(1) + "." */
    ksrv_send_pkt(0, 'G', dir_cmd, 3);

    char *text_buf = (char *)KERMIT_STAGE_ADDR;
    uint32_t tpos = 0;

    uint8_t seq = 0;
    char rtype = 0;
    static uint8_t rbuf[2048];

    while (true) {
        int n = ksrv_recv_pkt(&seq, &rtype, rbuf, sizeof(rbuf) - 1);
        if (n < 0) return -1;

        if (rtype == 'S') {
            static const uint8_t spar_ack[] = {'p', '*', ' ', '@', '-', '#', '&', '1', '~', ' ', '!'};
            ksrv_send_pkt(seq, 'Y', spar_ack, (int)sizeof(spar_ack));
            continue;
        }

        ksrv_send_pkt(seq, 'Y', (const uint8_t *)0, 0);

        if (rtype == 'E' || rtype == 'B') break;
        if (rtype == 'D' && n > 0 && tpos + (uint32_t)n + 1U < KERMIT_MAX_BYTES) {
            int decoded = ksrv_decode_kermit_text(rbuf, n, text_buf + tpos, (int)(KERMIT_MAX_BYTES - tpos));
            tpos += (uint32_t)decoded;
        }
    }
    text_buf[tpos] = '\0';

    char *line = text_buf;
    while (*line && count < max_entries) {
        char *eol = line;
        while (*eol && *eol != '\n' && *eol != '\r')
            eol++;
        char saved = *eol;
        *eol = '\0';

        bool ok = false;
        parse_ls_line(line, &entries[count], &ok);
        if (ok) count++;

        if (saved == '\0') break;
        line = eol + 1;
        while (*line == '\n' || *line == '\r')
            line++;
    }

    return count;
}

bool xtui_kermit_remote_get(const char *remote_name, const char *target_dir) {
    if (!remote_name || remote_name[0] == '\0') return false;

    draw_kermit_banner("Remote Kermit Get", "Requesting file from server...", remote_name);
    kermit_drain_input();

    int nlen = (int)strlen(remote_name);
    if (nlen > 90) nlen = 90;
    ksrv_send_pkt(0, 'R', (const uint8_t *)remote_name, nlen);

    static char fname[64];
    uint32_t bytes = kermit_receive(KERMIT_STAGE_ADDR, fname, sizeof(fname));
    if (bytes == 0) {
        xtui_message_box("Remote Get Error",
                         rx_aborted ? "Transfer aborted." : "Server did not send file:", remote_name);
        return false;
    }

    const char *save_name = (fname[0] != '\0') ? fname : remote_name;
    for (const char *p = save_name; *p; p++) {
        if (*p == '/' || *p == '\\') save_name = p + 1;
    }

    static char dst_path[160];
    if (strcmp(target_dir, "/") == 0)
        snprintf(dst_path, sizeof(dst_path), "/%s", save_name);
    else
        snprintf(dst_path, sizeof(dst_path), "%s/%s", target_dir, save_name);

    (void)fl_remove(dst_path);
    if (dst_path[0] == '/') (void)fl_remove(dst_path + 1);

    FILE *fdest = fl_fopen(dst_path, "wb");
    if (!fdest && dst_path[0] == '/') fdest = fl_fopen(dst_path + 1, "wb");
    if (!fdest) {
        xtui_message_box("Remote Save Error", "Cannot open SD file for write:", dst_path);
        return false;
    }

    reset_progress("SD");
    const uint8_t *src = (const uint8_t *)KERMIT_STAGE_ADDR;
    uint32_t written = 0;
    while (written < bytes) {
        uint32_t chunk = bytes - written;
        if (chunk > 8192U) chunk = 8192U;
        int w = fl_fwrite(src + written, 1, (int)chunk, fdest);
        if (w <= 0) break;
        written += (uint32_t)w;
        update_progress((uint32_t)w);
    }
    fl_fclose(fdest);

    static char info[64];
    snprintf(info, sizeof(info), "Downloaded %lu bytes:", (unsigned long)written);
    xtui_message_box("Remote Get OK", info, dst_path);
    return (written == bytes);
}

int xtui_kermit_remote_type(const char *remote_name, uint8_t *dst_buf, uint32_t max_bytes) {
    if (!remote_name || remote_name[0] == '\0' || !dst_buf || max_bytes < 2U) return -1;
    kermit_drain_input();

    int slen = (int)strlen(remote_name);
    if (slen > 90) slen = 90;
    uint8_t payload[100];
    payload[0] = 'T';
    payload[1] = K_TOCHAR(slen);
    memcpy(payload + 2, remote_name, (size_t)slen);

    ksrv_send_pkt(0, 'G', payload, slen + 2);

    uint8_t seq = 0;
    char rtype = 0;
    static uint8_t rbuf[512];
    uint32_t tpos = 0;

    while (true) {
        int n = ksrv_recv_pkt(&seq, &rtype, rbuf, sizeof(rbuf) - 1);
        if (n < 0) return -1;
        if (rtype == 'E') return -1;

        if (rtype == 'S') {
            static const uint8_t spar_ack[] = {'p', '*', ' ', '@', '-', '#', '&', '1', '~', ' ', '!'};
            ksrv_send_pkt(seq, 'Y', spar_ack, (int)sizeof(spar_ack));
            continue;
        }

        ksrv_send_pkt(seq, 'Y', (const uint8_t *)0, 0);
        if (rtype == 'D' && n > 0 && tpos + 1U < max_bytes) {
            int dec = ksrv_decode_kermit_text(rbuf, n, (char *)(dst_buf + tpos), (int)(max_bytes - tpos));
            tpos += (uint32_t)dec;
        }
        if (rtype == 'B') break;
    }
    dst_buf[tpos] = '\0';
    return (int)tpos;
}

bool xtui_kermit_remote_print(const char *remote_name) {
    if (!remote_name || remote_name[0] == '\0') return false;
    kermit_drain_input();

    char cmd[104];
    snprintf(cmd, sizeof(cmd), "lpr %s", remote_name);
    ksrv_send_pkt(0, 'C', (const uint8_t *)cmd, (int)strlen(cmd));

    uint8_t seq = 0;
    char rtype = 0;
    static uint8_t rbuf[256];
    bool ok = true;

    while (true) {
        int n = ksrv_recv_pkt(&seq, &rtype, rbuf, sizeof(rbuf) - 1);
        if (n < 0) return false;
        if (rtype == 'E') return false;
        if (rtype == 'S') {
            static const uint8_t spar_ack[] = {'p', '*', ' ', '@', '-', '#', '&', '1', '~', ' ', '!'};
            ksrv_send_pkt(seq, 'Y', spar_ack, (int)sizeof(spar_ack));
            continue;
        }
        ksrv_send_pkt(seq, 'Y', (const uint8_t *)0, 0);
        if (rtype == 'D' && n > 0) ok = false;
        if (rtype == 'Y' || rtype == 'B') break;
    }
    return ok;
}

bool xtui_kermit_remote_del(const char *remote_name) {
    if (!remote_name || remote_name[0] == '\0') return false;
    kermit_drain_input();

    int slen = (int)strlen(remote_name);
    if (slen > 90) slen = 90;
    uint8_t payload[100];
    payload[0] = 'E'; /* 'G' Generic Cmd: 'E' = REMOTE DELETE / ERASE */
    payload[1] = K_TOCHAR(slen);
    memcpy(payload + 2, remote_name, (size_t)slen);

    ksrv_send_pkt(0, 'G', payload, slen + 2);

    uint8_t seq = 0;
    char rtype = 0;
    static uint8_t rbuf[256];
    bool ok = false;

    while (true) {
        int n = ksrv_recv_pkt(&seq, &rtype, rbuf, sizeof(rbuf) - 1);
        if (n < 0) return false;
        if (rtype == 'E') return false;
        if (rtype == 'S') {
            static const uint8_t spar_ack[] = {'p', '*', ' ', '@', '-', '#', '&', '1', '~', ' ', '!'};
            ksrv_send_pkt(seq, 'Y', spar_ack, (int)sizeof(spar_ack));
            continue;
        }
        if (rtype == 'Y') {
            ok = true;
            break;
        }
        ksrv_send_pkt(seq, 'Y', (const uint8_t *)0, 0);
        if (rtype == 'B') {
            ok = true;
            break;
        }
    }
    return ok;
}

void xtui_kermit_remote_finish(void) {
    kermit_drain_input();
    ksrv_send_pkt(0, 'F', (const uint8_t *)0, 0);
    uint8_t seq = 0;
    char rtype = 0;
    uint8_t rbuf[32];
    (void)ksrv_recv_pkt(&seq, &rtype, rbuf, sizeof(rbuf) - 1);
}

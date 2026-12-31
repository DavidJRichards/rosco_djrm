#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <machine.h>
#include <sdfat.h>
#include "xtui_rom_api.h"
#include "../common/rosco_args.h"

#define DUART_SRA_REG ((volatile uint8_t *)0x00F00003UL)
#define DUART_RBA_REG ((volatile uint8_t *)0x00F00007UL)
#define DUART_TBA_REG ((volatile uint8_t *)0x00F00007UL)
#define DUART_SRB_REG ((volatile uint8_t *)0x00F00013UL)
#define DUART_RHRB_REG ((volatile uint8_t *)0x00F00017UL)

#define K_TOCHAR(x) ((uint8_t)(((x) + 32) & 0x7F))
#define K_UNCHAR(c) ((int)(((c) - 32) & 0x7F))

static uint8_t prev_ikbd_b = 0;

static void tx_byte(uint8_t ch) {
    while ((*DUART_SRA_REG & 0x04U) == 0) {
    }
    *DUART_TBA_REG = ch;
}

static int rx_byte_timeout(uint32_t spins) {
    while ((*DUART_SRA_REG & 0x01U) == 0) {
        if ((*DUART_SRB_REG & 0x01U) != 0) {
            uint8_t b = *DUART_RHRB_REG;
            if (prev_ikbd_b == 0xF6U && b == 0x01U) return -2;
            prev_ikbd_b = b;
        }
        if (spins-- == 0) return -1;
    }
    return (int)(*DUART_RBA_REG);
}

static void drain_rx(void) {
    while ((*DUART_SRA_REG & 0x01U) != 0)
        (void)*DUART_RBA_REG;
}

static void send_pkt(uint8_t seq, char type, const uint8_t *data, int dlen) {
    int len = dlen + 3;
    uint8_t lch = K_TOCHAR(len);
    uint8_t sch = K_TOCHAR(seq);
    uint32_t sum = (uint32_t)lch + (uint32_t)sch + (uint8_t)type;

    tx_byte(0x01U);
    tx_byte(lch);
    tx_byte(sch);
    tx_byte((uint8_t)type);
    for (int i = 0; i < dlen; i++) {
        sum += data[i];
        tx_byte(data[i]);
    }
    uint8_t chk = K_TOCHAR((sum + ((sum & 0xC0U) >> 6)) & 0x3FU);
    tx_byte(chk);
    tx_byte(0x0DU);
}

static int recv_pkt(uint8_t *out_seq, char *out_type, uint8_t *out_data, int max_data) {
    prev_ikbd_b = 0;
    int x;
    while (true) {
        x = rx_byte_timeout(5000000UL);
        if (x < 0) return x;
        if ((x & 0x7F) == 0x01) break;
    }

    int lch = rx_byte_timeout(2000000UL);
    int sch = rx_byte_timeout(2000000UL);
    int tch = rx_byte_timeout(2000000UL);
    if (lch < 0 || sch < 0 || tch < 0) return -1;

    int plen = K_UNCHAR(lch);
    *out_seq = (uint8_t)K_UNCHAR(sch);
    *out_type = (char)(tch & 0x7F);

    int dlen = 0;
    if (plen == 0) {
        int hi = rx_byte_timeout(2000000UL);
        int lo = rx_byte_timeout(2000000UL);
        int hc = rx_byte_timeout(2000000UL);
        if (hi < 0 || lo < 0 || hc < 0) return -1;
        dlen = (K_UNCHAR(hi) * 95 + K_UNCHAR(lo)) - 1;
    } else {
        dlen = plen - 3;
    }
    if (dlen < 0) dlen = 0;

    int stored = 0;
    for (int i = 0; i < dlen; i++) {
        int b = rx_byte_timeout(2000000UL);
        if (b < 0) return -1;
        if (stored < max_data) out_data[stored++] = (uint8_t)b;
    }
    while (true) {
        int b = rx_byte_timeout(2000000UL);
        if (b < 0) return -1;
        if ((b & 0x7F) == 0x0D || (b & 0x7F) == 0x0A) break;
    }
    if (stored < max_data) out_data[stored] = '\0';
    return stored;
}

static int decode_kermit_text(const uint8_t *src, int slen, char *dst, int max_dst) {
    int di = 0;
    for (int i = 0; i < slen && di + 1 < max_dst; i++) {
        uint8_t c = src[i];
        if (c == '~' && i + 2 < slen) {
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

static void drain_server_stream(bool print_packets) {
    uint8_t seq = 0;
    char rtype = 0;
    static uint8_t rbuf[512];
    static char text_buf[16384];
    int tpos = 0;

    while (true) {
        int n = recv_pkt(&seq, &rtype, rbuf, sizeof(rbuf) - 1);
        if (n < 0) {
            printf("[TIMEOUT / ABORT]\r\n");
            break;
        }
        if (rtype == 'S') {
            static const uint8_t spar_ack[] = {'p', '*', ' ', '@', '-', '#', '&', '1', '~', ' ', '!'};
            send_pkt(seq, 'Y', spar_ack, (int)sizeof(spar_ack));
            continue;
        }
        send_pkt(seq, 'Y', (const uint8_t *)0, 0);

        if (rtype == 'D' && n > 0 && tpos + 1 < (int)sizeof(text_buf)) {
            tpos += decode_kermit_text(rbuf, n, text_buf + tpos, (int)sizeof(text_buf) - tpos);
        } else if ((rtype == 'Y' || rtype == 'E' || rtype == 'X') && n > 0 && print_packets) {
            static char msg[256];
            decode_kermit_text(rbuf, n, msg, sizeof(msg));
            printf("[%c] %s\r\n", rtype, msg);
        }
        if (rtype == 'Y' || rtype == 'E' || rtype == 'B') break;
    }

    text_buf[tpos] = '\0';
    if (tpos > 0) {
        printf("%s\r\n", text_buf);
    }
}

static void send_generic_arg(char subcmd, const char *arg) {
    int slen = (int)strlen(arg);
    if (slen > 90) slen = 90;
    uint8_t payload[100];
    payload[0] = (uint8_t)subcmd;
    payload[1] = K_TOCHAR(slen);
    memcpy(payload + 2, arg, (size_t)slen);
    drain_rx();
    send_pkt(0, 'G', payload, slen + 2);
    drain_server_stream(true);
}

static void build_sd_path(char *out, size_t out_sz, const char *cwd, const char *arg) {
    if (arg[0] == '/') {
        snprintf(out, out_sz, "%s", arg);
    } else if (strcmp(cwd, "/") == 0) {
        snprintf(out, out_sz, "/%s", arg);
    } else {
        snprintf(out, out_sz, "%s/%s", cwd, arg);
    }
}

static void list_sd_dir(const char *path) {
    FL_DIR dir;
    struct fs_dir_ent ent;
    if (!fl_opendir(path, &dir)) {
        printf("Cannot open local directory: %s\r\n", path);
        return;
    }
    printf("Local SD directory (%s):\r\n", path);
    while (fl_readdir(&dir, &ent) == 0) {
        if (ent.filename[0] == '.') continue;
        if (ent.is_dir)
            printf("  [%-24s]  <DIR>\r\n", ent.filename);
        else
            printf("   %-24s  %8lu\r\n", ent.filename, (unsigned long)ent.size);
    }
    fl_closedir(&dir);
}

static void read_line(char *buf, size_t max_len) {
    size_t n = 0;
    while (true) {
        char c = (char)mcInputchar();
        if (c == '\r' || c == '\n') {
            mcPrint("\r\n");
            break;
        } else if ((c == 0x08 || c == 0x7F) && n > 0) {
            n--;
            mcPrint("\x08 \x08");
        } else if (c >= 32 && c < 127 && n + 1 < max_len) {
            buf[n++] = c;
            mcPrintchar(c);
        }
    }
    buf[n] = '\0';
}

int kmain(void) {
    bool sd_ok = (SD_check_support() && SD_FAT_initialize());
    const xtui_rom_api_t *rom = xtui_rom_get_api();
    char local_cwd[64] = "/";
    int argc = 0;
    char **argv = NULL;
    bool has_init_cmd = (rosco_get_args(&argc, &argv) && argc >= 2 && argv[1][0] != '\0');

    mcPrint("\x1b[0;37;40m\x1b[2J\x1b[H");
    printf("rosco_m68k Interactive Kermit Client Console\r\n");
    printf("  XTUI ROM API: %s | SD Card: %s\r\n", rom ? "Available (0x00E70008)" : "Not Found",
           sd_ok ? "Ready" : "Unavailable");
    printf("  Remote: dir | cd <dir> | type <file> | print <file> | fin\r\n");
    printf("  Local : lls | lcd <dir> | get | put <file> | q\r\n\r\n");

    char line[128];
    while (true) {
        if (has_init_cmd) {
            strncpy(line, argv[1], sizeof(line) - 1);
            line[sizeof(line) - 1] = '\0';
            printf("kcli [%s]> %s\r\n", local_cwd, line);
            has_init_cmd = false;
        } else {
            printf("kcli [%s]> ", local_cwd);
            read_line(line, sizeof(line));
        }
        if (line[0] == '\0') continue;

        if (strcmp(line, "q") == 0 || strcmp(line, "quit") == 0) {
            break;
        } else if (strcmp(line, "dir") == 0) {
            send_generic_arg('D', ".");
        } else if (strncmp(line, "cd ", 3) == 0) {
            send_generic_arg('C', line + 3);
        } else if (strncmp(line, "type ", 5) == 0) {
            send_generic_arg('T', line + 5);
        } else if (strncmp(line, "print ", 6) == 0) {
            char cmd[104];
            snprintf(cmd, sizeof(cmd), "lpr %s", line + 6);
            drain_rx();
            send_pkt(0, 'C', (const uint8_t *)cmd, (int)strlen(cmd));
            drain_server_stream(true);
        } else if (strcmp(line, "fin") == 0) {
            drain_rx();
            send_pkt(0, 'F', (const uint8_t *)0, 0);
            drain_server_stream(true);
        } else if (strcmp(line, "lls") == 0) {
            if (sd_ok) list_sd_dir(local_cwd);
        } else if (strncmp(line, "lcd ", 4) == 0) {
            const char *arg = line + 4;
            if (strcmp(arg, "..") == 0) {
                char *slash = strrchr(local_cwd, '/');
                if (slash && slash != local_cwd)
                    *slash = '\0';
                else
                    strcpy(local_cwd, "/");
            } else {
                char next_dir[64];
                build_sd_path(next_dir, sizeof(next_dir), local_cwd, arg);
                FL_DIR d;
                if (sd_ok && fl_opendir(next_dir, &d)) {
                    fl_closedir(&d);
                    strcpy(local_cwd, next_dir);
                } else {
                    printf("Local directory not found: %s\r\n", next_dir);
                }
            }
        } else if (strcmp(line, "get") == 0) {
            if (!rom || !sd_ok) {
                printf("Requires XTUI ROM API (0x00E70008) and SD card.\r\n");
            } else {
                rom->tui_init();
                (void)rom->kermit_get(local_cwd);
                rom->tui_shutdown();
                mcPrint("\x1b[0;37;40m\x1b[2J\x1b[H");
            }
        } else if (strncmp(line, "put ", 4) == 0) {
            if (!rom || !sd_ok) {
                printf("Requires XTUI ROM API (0x00E70008) and SD card.\r\n");
            } else {
                char path[128];
                build_sd_path(path, sizeof(path), local_cwd, line + 4);
                FILE *f = fl_fopen(path, "rb");
                if (!f && path[0] == '/') f = fl_fopen(path + 1, "rb");
                if (!f) {
                    printf("Local file not found: %s\r\n", path);
                } else {
                    fl_fseek(f, 0L, SEEK_END);
                    uint32_t fsz = (uint32_t)fl_ftell(f);
                    fl_fclose(f);
                    const char *base = strrchr(path, '/');
                    base = base ? (base + 1) : path;
                    rom->tui_init();
                    (void)rom->kermit_send(path, base, 0, fsz);
                    rom->tui_shutdown();
                    mcPrint("\x1b[0;37;40m\x1b[2J\x1b[H");
                }
            }
        } else {
            printf("Commands: dir | cd <dir> | type <f> | print <f> | fin | lls | lcd <dir> | get | put <f> | q\r\n");
        }
    }

    return 0;
}


#include "xtui_kermit.h"
#include "xtui.h"
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <machine.h>
#include <sdfat.h>
#include "cdefs.h"
#include "kermit.h"

#define DUART_SRA_REG  ((volatile uint8_t *)0x00F00003UL)
#define DUART_RBA_REG  ((volatile uint8_t *)0x00F00007UL)
#define DUART_TBA_REG  ((volatile uint8_t *)0x00F00007UL)
#define DUART_SRB_REG  ((volatile uint8_t *)0x00F00013UL)
#define DUART_RHRB_REG ((volatile uint8_t *)0x00F00017UL)

/* 1 MB mark: safely above xtui _bss_end (0x0006D0E0) & 0x00080000, well below %sp (0x004FF990) */
#define KERMIT_STAGE_ADDR 0x00100000UL
#define KERMIT_MAX_BYTES  0x00100000UL

static UCHAR o_buf[OBUFLEN + 8];
static UCHAR i_buf[OBUFLEN + 8];
static struct k_data     k;
static struct k_response response;

static uint8_t *rx_start_ptr;
static uint8_t *rx_cur_ptr;
static bool     rx_aborted;

static int duart_rx_byte(void) {
    while ((*DUART_SRA_REG & 0x01U) == 0) {
        if ((*DUART_SRB_REG & 0x01U) != 0) {
            uint8_t sc = *DUART_RHRB_REG;
            if (sc == 0x01U) {
                rx_aborted = true;
                return -1;
            }
        }
    }
    return (int)(*DUART_RBA_REG);
}

static void duart_tx_byte(uint8_t ch) {
    while ((*DUART_SRA_REG & 0x04U) == 0) { }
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
    for (int i = 0; i < n; i++) duart_tx_byte(*p++);
    return X_OK;
}

static int openfile(struct k_data *kd, UCHAR *s, int mode) {
    (void)kd; (void)s; (void)mode;
    return X_OK;
}

static ULONG fileinfo(struct k_data *kd, UCHAR *filename, UCHAR *buf, int buflen, short *type, short mode) {
    (void)kd; (void)filename; (void)buflen; (void)mode;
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
    return X_OK;
}

static int closefile(struct k_data *kd, UCHAR c, int mode) {
    (void)kd; (void)c; (void)mode;
    return X_OK;
}

/* Verbatim copy of memmon/kermit.c's kermit_receive() */
static uint32_t kermit_receive(uint32_t dest_addr, char *filename_out, uint32_t max_name_len) {
    int status, rx_len;
    uint8_t *inbuf;
    short r_slot;

    rx_start_ptr = (uint8_t *)(uintptr_t)dest_addr;
    rx_cur_ptr   = rx_start_ptr;
    if (filename_out && max_name_len > 0) filename_out[0] = '\0';

    rx_aborted = false;
    memset(&k, 0, sizeof(k));
    memset(&response, 0, sizeof(response));

    k.xfermode = 1;
    k.remote   = 1;
    k.binary   = 1;
    k.parity   = 0;
    k.bct      = 3;
    k.ikeep    = 1;

    k.zinbuf   = i_buf;
    k.zinlen   = OBUFLEN;
    k.obuf     = o_buf;
    k.obuflen  = OBUFLEN;

    k.rxd      = readpkt;
    k.txd      = tx_data;
    k.ixd      = inchk;
    k.openf    = openfile;
    k.finfo    = fileinfo;
    k.readf    = readfile;
    k.writef   = writefile;
    k.closef   = closefile;

    mcBusywait(100000);
    status = kermit(K_INIT, &k, 0, 0, "", &response);
    if (status != X_OK) return 0;

    while (status != X_DONE) {
        inbuf  = getrslot(&k, &r_slot);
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

static void draw_kermit_banner(const char *title, const char *line1, const char *line2) {
    int w = 52, h = 6;
    int x = ((int)xtui_cols() - w) / 2;
    int y = ((int)xtui_rows() - h) / 2;
    uint8_t attr = XTUI_ATTR(XTUI_COL_WHITE, XTUI_COL_BLUE);
    xtui_fill_rect(x, y, w, h, ' ', attr);
    xtui_draw_box(x, y, w, h, true, title, attr);
    if (line1) xtui_puts_clipped(x + 2, y + 2, w - 4, line1, attr);
    if (line2) xtui_puts_clipped(x + 2, y + 3, w - 4, line2, attr);
    xtui_refresh();
}

bool xtui_kermit_get(const char *target_dir) {
    draw_kermit_banner("E-Kermit Receive", "Send file from host now (115200 8N1)...", "Press [Esc] on IKBD to abort");

    while ((*DUART_SRA_REG & 0x01U) != 0) (void)*DUART_RBA_REG;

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

    char clean_name[16];
    int cn = 0;
    for (int i = 0; base_name[i] != '\0' && cn < 12; i++) {
        char c = base_name[i];
        if (c == '~' || c == ' ') continue;
        clean_name[cn++] = (char)toupper((unsigned char)c);
    }
    clean_name[cn] = '\0';

    static char dst_path[160];
    static char orig_dst[160];
    static char tmp_path[160];
    static char info[64];

    if (strcmp(target_dir, "/") == 0) {
        snprintf(dst_path, sizeof(dst_path), "/%s", clean_name);
        snprintf(orig_dst, sizeof(orig_dst), "/%s", base_name);
        snprintf(tmp_path, sizeof(tmp_path), "/KERMIT.TMP");
    } else {
        snprintf(dst_path, sizeof(dst_path), "%s/%s", target_dir, clean_name);
        snprintf(orig_dst, sizeof(orig_dst), "%s/%s", target_dir, base_name);
        snprintf(tmp_path, sizeof(tmp_path), "%s/KERMIT.TMP", target_dir);
    }

    (void)fl_remove(tmp_path);
    if (tmp_path[0] == '/') (void)fl_remove(tmp_path + 1);

    FILE *fout = fl_fopen(tmp_path, "wb");
    if (!fout && tmp_path[0] == '/') fout = fl_fopen(tmp_path + 1, "wb");
    if (!fout) {
        xtui_message_box("Kermit Save Error", "Cannot open temp file:", tmp_path);
        return false;
    }

    const uint8_t *src = (const uint8_t *)KERMIT_STAGE_ADDR;
    uint32_t written = 0;
    while (written < bytes) {
        uint32_t chunk = bytes - written;
        if (chunk > 4096U) chunk = 4096U;
        int w = fl_fwrite(src + written, 1, (int)chunk, fout);
        if (w <= 0) break;
        written += (uint32_t)w;
    }
    fl_fclose(fout);

    if (written != bytes) {
        (void)fl_remove(tmp_path);
        if (tmp_path[0] == '/') (void)fl_remove(tmp_path + 1);
        xtui_message_box("Kermit Save Error", "Incomplete temp write; kept original:", dst_path);
        return false;
    }

    (void)fl_remove(orig_dst);
    if (orig_dst[0] == '/') (void)fl_remove(orig_dst + 1);
    (void)fl_remove(dst_path);
    if (dst_path[0] == '/') (void)fl_remove(dst_path + 1);

    FILE *fdest = fl_fopen(dst_path, "wb");
    if (!fdest && dst_path[0] == '/') fdest = fl_fopen(dst_path + 1, "wb");
    if (!fdest) fdest = fl_fopen(orig_dst, "wb");
    if (!fdest && orig_dst[0] == '/') fdest = fl_fopen(orig_dst + 1, "wb");
    if (!fdest) {
        xtui_message_box("Kermit Save Error", "Saved in KERMIT.TMP; cannot open:", dst_path);
        return false;
    }

    uint32_t final_written = 0;
    while (final_written < bytes) {
        uint32_t chunk = bytes - final_written;
        if (chunk > 4096U) chunk = 4096U;
        int w = fl_fwrite(src + final_written, 1, (int)chunk, fdest);
        if (w <= 0) break;
        final_written += (uint32_t)w;
    }
    fl_fclose(fdest);

    if (final_written == bytes) {
        (void)fl_remove(tmp_path);
        if (tmp_path[0] == '/') (void)fl_remove(tmp_path + 1);
    }

    snprintf(info, sizeof(info), "Saved %lu bytes:", (unsigned long)final_written);
    xtui_message_box("Kermit Receive OK", info, dst_path);
    return (final_written == bytes);
}

bool xtui_kermit_send(const char *full_path, const char *short_name) {
    (void)full_path; (void)short_name;
    xtui_message_box("Kermit Send", "Disabled while -DRECVONLY matches memmon.", "");
    return false;
}

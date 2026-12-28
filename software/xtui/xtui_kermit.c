#include "xtui_kermit.h"
#include "xtui.h"
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <machine.h>
#include <sdfat.h>
#include "cdefs.h"
#include "kermit.h"

extern uint32_t read_by_cluster(uint32_t cluster, uint32_t file_size, uint8_t *dst, uint32_t max_bytes);

#define DUART_SRA_REG  ((volatile uint8_t *)0x00F00003UL)
#define DUART_RBA_REG  ((volatile uint8_t *)0x00F00007UL)
#define DUART_TBA_REG  ((volatile uint8_t *)0x00F00007UL)
#define DUART_SRB_REG  ((volatile uint8_t *)0x00F00013UL)
#define DUART_RHRB_REG ((volatile uint8_t *)0x00F00017UL)

/* 1 MB mark: safely above xtui _bss_end (0x0006D0E0) & 0x00080000, well below %sp (0x004FF990) */
#define KERMIT_STAGE_ADDR XTUI_STAGE_ADDR
#define KERMIT_MAX_BYTES  XTUI_STAGE_MAX_BYTES

static UCHAR o_buf[OBUFLEN + 8];
static UCHAR i_buf[OBUFLEN + 8];
static struct k_data     k;
static struct k_response response;

static uint8_t *rx_start_ptr;
static uint8_t *rx_cur_ptr;
static bool     rx_aborted;
static uint8_t  prev_ikbd_b;

static uint32_t prog_bytes;
static uint32_t prog_next_tick;
static uint8_t  prog_dots;
static char     prog_label[24];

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
    prog_bytes     = 0;
    prog_next_tick = 4096UL;
    prog_dots      = 0;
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

    xtui_puts_clipped(x + 2, y + 4, w - 4, bar, XTUI_ATTR(XTUI_COL_YELLOW, XTUI_COL_BLUE));
    xtui_refresh();
}

static int duart_rx_byte(void) {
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
    update_progress((uint32_t)n);
    return X_OK;
}

static int closefile(struct k_data *kd, UCHAR c, int mode) {
    (void)kd; (void)c; (void)mode;
    return X_OK;
}

static uint32_t kermit_receive(uint32_t dest_addr, char *filename_out, uint32_t max_name_len) {
    int status, rx_len;
    uint8_t *inbuf;
    short r_slot;

    rx_start_ptr = (uint8_t *)(uintptr_t)dest_addr;
    rx_cur_ptr   = rx_start_ptr;
    if (filename_out && max_name_len > 0) filename_out[0] = '\0';

    rx_aborted  = false;
    prev_ikbd_b = 0;
    reset_progress("RX");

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
    if (strcmp(target_dir, "/") == 0) snprintf(dst_path, sizeof(dst_path), "/%s", clean_name);
    else                              snprintf(dst_path, sizeof(dst_path), "%s/%s", target_dir, clean_name);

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
    tx_cur_ptr   += chunk;
    tx_rem_bytes -= chunk;
    update_progress(chunk);
    kd->zinptr = kd->zinbuf;
    kd->zincnt = (int)chunk - 1;
    return (int)(*kd->zinptr++) & 0xFF;
}

static ULONG tx_fileinfo(struct k_data *kd, UCHAR *filename, UCHAR *buf, int buflen, short *type, short mode) {
    (void)kd; (void)filename; (void)buflen; (void)mode;
    buf[0] = 0;
    *type  = 1;
    return (ULONG)tx_rem_bytes;
}

extern uint32_t read_by_cluster(uint32_t cluster, uint32_t file_size, uint8_t *dst, uint32_t max_bytes);

extern uint32_t read_by_cluster(uint32_t cluster, uint32_t file_size, uint8_t *dst, uint32_t max_bytes);

bool xtui_kermit_send(const char *full_path, const char *short_name, uint32_t cluster, uint32_t file_size) {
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

    tx_cur_ptr   = stage;
    tx_rem_bytes = (uint32_t)n;
    rx_aborted   = false;
    prev_ikbd_b  = 0;
    reset_progress("TX");

    draw_kermit_banner("E-Kermit Send", "Start Kermit receiver on host now...", short_name);
    while ((*DUART_SRA_REG & 0x01U) != 0) (void)*DUART_RBA_REG;

    const char *base_name = short_name;
    for (const char *p = short_name; *p; p++) {
        if (*p == '/' || *p == '\\') base_name = p + 1;
    }

    memset(&k, 0, sizeof(k));
    memset(&response, 0, sizeof(response));

    k.xfermode = 1;
    k.remote   = 0;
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
    k.finfo    = tx_fileinfo;
    k.readf    = tx_readfile;
    k.writef   = writefile;
    k.closef   = closefile;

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
        printf("Received %lu bytes (%s) to 0x%08lX\r\n",
               (unsigned long)bytes, fname[0] ? fname : "unknown", (unsigned long)XTUI_STAGE_ADDR);
    }
}

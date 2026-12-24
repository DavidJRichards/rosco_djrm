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

/* Reuse staging area at 0x00040000..0x0007FFFF (256 KB max transfer while xtui runs at 0x00080000) */
#define KERMIT_STAGE_ADDR 0x00040000UL
#define KERMIT_MAX_BYTES  0x00040000UL

static UCHAR o_buf[OBUFLEN + 8];
static UCHAR i_buf[OBUFLEN + 8];
static struct k_data     kd;
static struct k_response kresp;

static uint8_t *xfer_base;
static uint8_t *xfer_cur;
static uint32_t xfer_rem;
static bool     xfer_aborted;

static int km_rx_byte(void) {
    while ((*DUART_SRA_REG & 0x01U) == 0) {
        if ((*DUART_SRB_REG & 0x01U) != 0) {
            uint8_t sc = *DUART_RHRB_REG;
            if (sc == 0x01U) { /* Atari ST IKBD Esc make code */
                xfer_aborted = true;
                return -1;
            }
        }
    }
    return (int)(*DUART_RBA_REG);
}

static void km_tx_byte(uint8_t ch) {
    while ((*DUART_SRA_REG & 0x04U) == 0) { }
    *DUART_TBA_REG = ch;
}

static int km_inchk(struct k_data *k) {
    (void)k;
    return ((*DUART_SRA_REG & 0x01U) != 0) ? 1 : -1;
}

static int km_readpkt(struct k_data *k, UCHAR *p, int len) {
    (void)len;
    int x, n = 0;
    short flag = 0;
    UCHAR c;

    while (1) {
        x = km_rx_byte();
        if (x < 0) return -1;

        c = (k->parity) ? (UCHAR)(x & 0x7F) : (UCHAR)(x & 0xFF);
        if (!flag && c != k->r_soh) continue;

        if (c == k->r_soh) {
            flag = 1;
            continue;
        } else if (c == k->r_eom || c == '\012') {
            return n;
        } else {
            if (n++ > k->r_maxlen) return 0;
            *p++ = (UCHAR)(x & 0xFF);
        }
    }
}

static int km_txdata(struct k_data *k, UCHAR *p, int n) {
    (void)k;
    for (int i = 0; i < n; i++) km_tx_byte(*p++);
    return X_OK;
}

static int km_openfile(struct k_data *k, UCHAR *s, int mode) {
    (void)k; (void)s; (void)mode;
    return X_OK;
}

static ULONG km_fileinfo(struct k_data *k, UCHAR *filename, UCHAR *buf, int buflen, short *type, short mode) {
    (void)k; (void)filename; (void)buflen; (void)mode;
    buf[0] = 0;
    *type  = 1;
    return (ULONG)xfer_rem;
}

static int km_readfile(struct k_data *k) {
    if (xfer_rem == 0) return -1;
    uint32_t chunk = (xfer_rem > (uint32_t)k->zinlen) ? (uint32_t)k->zinlen : xfer_rem;
    memcpy(k->zinbuf, xfer_cur, chunk);
    xfer_cur += chunk;
    xfer_rem -= chunk;
    k->zinptr = k->zinbuf;
    k->zincnt = (int)chunk - 1;
    return (int)(*k->zinptr++) & 0xFF;
}

static int km_writefile(struct k_data *k, UCHAR *s, int n) {
    (void)k;
    uint32_t cur_off = (uint32_t)(xfer_cur - xfer_base);
    if (cur_off + (uint32_t)n > KERMIT_MAX_BYTES) return X_ERROR;
    memcpy(xfer_cur, s, (size_t)n);
    xfer_cur += n;
    return X_OK;
}

static int km_closefile(struct k_data *k, UCHAR c, int mode) {
    (void)k; (void)c; (void)mode;
    return X_OK;
}

static void init_kermit_struct(void) {
    memset(&kd, 0, sizeof(kd));
    memset(&kresp, 0, sizeof(kresp));

    kd.xfermode = 1;
    kd.remote   = 1;
    kd.binary   = 1;
    kd.parity   = 0;
    kd.bct      = 3;
    kd.ikeep    = 1;

    kd.zinbuf   = i_buf;
    kd.zinlen   = OBUFLEN;
    kd.obuf     = o_buf;
    kd.obuflen  = OBUFLEN;
    kd.xdata    = kd.xdatabuf;

    kd.rxd      = km_readpkt;
    kd.txd      = km_txdata;
    kd.ixd      = km_inchk;
    kd.openf    = km_openfile;
    kd.finfo    = km_fileinfo;
    kd.readf    = km_readfile;
    kd.writef   = km_writefile;
    kd.closef   = km_closefile;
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

    xfer_base    = (uint8_t *)KERMIT_STAGE_ADDR;
    xfer_cur     = xfer_base;
    xfer_rem     = 0;
    xfer_aborted = false;

    init_kermit_struct();
    mcBusywait(50000);

    int status = kermit(K_INIT, &kd, 0, 0, "", &kresp);
    if (status != X_OK) {
        xtui_message_box("Kermit Error", "Kermit K_INIT failed.", "");
        return false;
    }

    while (status != X_DONE) {
        short r_slot = -1;
        uint8_t *inbuf = getrslot(&kd, &r_slot);
        int rx_len = kd.rxd(&kd, inbuf, P_PKTLEN);
        if (rx_len < 1) {
            if (r_slot >= 0) freerslot(&kd, r_slot);
            if (rx_len < 0 || xfer_aborted) {
                xtui_message_box("Kermit Receive", "Transfer aborted.", "");
                return false;
            }
            continue;
        }
        status = kermit(K_RUN, &kd, r_slot, rx_len, "", &kresp);
        if (status == X_ERROR) {
            xtui_message_box("Kermit Error", "Protocol error during receive.", "");
            return false;
        }
    }

    uint32_t bytes = (uint32_t)(xfer_cur - xfer_base);
    if (bytes == 0 || kresp.filename[0] == '\0') {
        xtui_message_box("Kermit Receive", "No file data received.", "");
        return false;
    }

    /* Strip host directory components and build destination SD path */
    const char *raw = (const char *)kresp.filename;
    const char *base_name = raw;
    for (const char *p = raw; *p; p++) {
        if (*p == '/' || *p == '\\') base_name = p + 1;
    }

    char dst_path[160];
    if (strcmp(target_dir, "/") == 0) snprintf(dst_path, sizeof(dst_path), "/%s", base_name);
    else                              snprintf(dst_path, sizeof(dst_path), "%s/%s", target_dir, base_name);

    FILE *fout = fl_fopen(dst_path, "wb");
    if (!fout && dst_path[0] == '/') fout = fl_fopen(dst_path + 1, "wb");
    if (!fout) {
        xtui_message_box("Kermit Save Error", "Cannot open SD file for write:", dst_path);
        return false;
    }

    int written = fl_fwrite(xfer_base, 1, bytes, fout);
    fl_fclose(fout);

    char info[64];
    snprintf(info, sizeof(info), "Saved %d bytes:", written);
    xtui_message_box("Kermit Receive OK", info, dst_path);
    return (written == (int)bytes);
}

bool xtui_kermit_send(const char *full_path, const char *short_name) {
    FILE *fin = fl_fopen(full_path, "rb");
    if (!fin && full_path[0] == '/') fin = fl_fopen(full_path + 1, "rb");
    if (!fin) {
        xtui_message_box("Kermit Send Error", "Cannot open source file:", full_path);
        return false;
    }

    xfer_base = (uint8_t *)KERMIT_STAGE_ADDR;
    int n = fl_fread(xfer_base, 1, KERMIT_MAX_BYTES, fin);
    fl_fclose(fin);
    if (n <= 0) {
        xtui_message_box("Kermit Send Error", "Empty or unreadable file:", full_path);
        return false;
    }

    xfer_cur     = xfer_base;
    xfer_rem     = (uint32_t)n;
    xfer_aborted = false;

    draw_kermit_banner("E-Kermit Send", "Start Kermit receiver on host now...", short_name);
    while ((*DUART_SRA_REG & 0x01U) != 0) (void)*DUART_RBA_REG;

    const char *base_name = short_name;
    for (const char *p = short_name; *p; p++) {
        if (*p == '/' || *p == '\\') base_name = p + 1;
    }

    init_kermit_struct();
    kd.remote = 0;
//    kd.bct    = 1;
    UCHAR *flist[2];
    UCHAR fname_buf[64];
    strncpy((char *)fname_buf, base_name, sizeof(fname_buf) - 1);
    fname_buf[sizeof(fname_buf) - 1] = '\0';
    flist[0] = fname_buf;
    flist[1] = (UCHAR *)0;
    kd.filelist = flist;

    int status = kermit(K_INIT, &kd, 0, 0, "", &kresp);
    if (status == X_OK) status = kermit(K_SEND, &kd, 0, 0, "", &kresp);
    if (status != X_OK) {
        xtui_message_box("Kermit Send Error", "Kermit K_SEND init failed.", "");
        return false;
    }

    while (status != X_DONE) {
        short r_slot = -1;
        uint8_t *inbuf = getrslot(&kd, &r_slot);
        int rx_len = kd.rxd(&kd, inbuf, P_PKTLEN);
        if (rx_len < 1) {
            if (r_slot >= 0) freerslot(&kd, r_slot);
            if (rx_len < 0 || xfer_aborted) {
                xtui_message_box("Kermit Send", "Transfer aborted.", "");
                return false;
            }
            continue;
        }
        status = kermit(K_RUN, &kd, r_slot, rx_len, "", &kresp);
        if (status == X_ERROR) {
            const char *emsg = (r_slot >= 0 && kd.ipktinfo[r_slot].dat)
                               ? (const char *)kd.ipktinfo[r_slot].dat
                               : "Protocol error during send.";
            xtui_message_box("Kermit Error", emsg, "");
            return false;
        }
    }

    char info[64];
    snprintf(info, sizeof(info), "Sent %d bytes:", n);
    xtui_message_box("Kermit Send OK", info, short_name);
    return true;
}

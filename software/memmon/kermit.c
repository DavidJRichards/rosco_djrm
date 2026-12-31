#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <machine.h>
#include <ctype.h>
#include <sdfat.h>
#include "easy68k/easy68k.h"
#include "term.h"
#include "cdefs.h"
#include "kermit.h"
#include "kermit_rx.h"

extern uint32_t last_load_addr;

/* Place large E-Kermit sliding-window buffers safely in upper RAM */
static UCHAR o_buf[OBUFLEN + 8];
static UCHAR i_buf[OBUFLEN + 8];
static struct k_data k;
static struct k_response response;

static uint8_t *rx_start_ptr;
static uint8_t *rx_cur_ptr;

#define DUART_SRA_REG ((volatile uint8_t *)0x00F00003)
#define DUART_CRA_REG ((volatile uint8_t *)0x00F00005)
#define DUART_RBA_REG ((volatile uint8_t *)0x00F00007)
#define DUART_TBA_REG ((volatile uint8_t *)0x00F00007)
#define DUART_SRB_REG ((volatile uint8_t *)0x00F00013)
#define DUART_RHRB_REG ((volatile uint8_t *)0x00F00017)

static uint32_t rx_dot_accum = 0;
static uint8_t rx_dot_col = 0;
static bool rx_aborted = false;

static int duart_rx_byte(void) {
    while ((*DUART_SRA_REG & 0x01U) == 0) {
        /* Poll IKBD (DUART Channel B) directly for Esc key-down scancode (0x01) */
        if ((*DUART_SRB_REG & 0x01U) != 0) {
            uint8_t sc = *DUART_RHRB_REG;
            if (sc == 0x01U) { /* Atari ST IKBD Esc key make code */
                rx_aborted = true;
                return -1;
            }
        }
    }
    return (int)(*DUART_RBA_REG);
}

static void console_only_putchar(char c) {
    while ((*DUART_SRA_REG & 0x04U) == 0) {
    }                      /* Let any active Kermit TX byte finish */
    *DUART_CRA_REG = 0x08; /* Disable DUART TX so serial stays silent */
    mcPrintchar(c);        /* Render on Xosera XANSI display only */
    *DUART_CRA_REG = 0x04; /* Re-enable DUART TX */
}

static void duart_tx_byte(uint8_t ch) {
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
    for (int i = 0; i < n; i++) {
        duart_tx_byte(*p++);
    }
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
    memcpy(rx_cur_ptr, s, (size_t)n);
    rx_cur_ptr += n;
    rx_dot_accum += (uint32_t)n;
#if 0
    if (rx_dot_accum >= 4096UL) {
        rx_dot_accum = 0UL;
#else
    while (rx_dot_accum >= 2048UL) {
        rx_dot_accum -= 2048UL;
#endif
        console_only_putchar('.');
        if (++rx_dot_col >= 64U) {
            rx_dot_col = 0;
            console_only_putchar('\r');
            console_only_putchar('\n');
        }
    }
    return X_OK;
}

static int closefile(struct k_data *kd, UCHAR c, int mode) {
    (void)kd;
    (void)c;
    (void)mode;
    return X_OK;
}

uint32_t kermit_receive(uint32_t dest_addr, char *filename_out, uint32_t max_name_len) {
    int status, rx_len;
    uint8_t *inbuf;
    short r_slot;

    rx_start_ptr = (uint8_t *)(uintptr_t)dest_addr;
    rx_cur_ptr = rx_start_ptr;
    if (filename_out && max_name_len > 0) filename_out[0] = '\0';

    rx_dot_accum = 0;
    rx_dot_col = 0;
    rx_aborted = false;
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
    if (status != X_OK) {
        return 0;
    }

    while (status != X_DONE) {
        inbuf = getrslot(&k, &r_slot);
        rx_len = k.rxd(&k, inbuf, P_PKTLEN);

        if (rx_len < 1) {
            freerslot(&k, r_slot);
            if (rx_len < 0) return 0;
        }

        status = kermit(K_RUN, &k, r_slot, rx_len, "", &response);
        if (status == X_ERROR) {
            return 0;
        }
    }

    if (filename_out && max_name_len > 1 && response.filename[0] != '\0') {
        strncpy(filename_out, (const char *)response.filename, max_name_len - 1);
        filename_out[max_name_len - 1] = '\0';
    }

    return (uint32_t)(rx_cur_ptr - rx_start_ptr);
}

static void save_buffer_to_sd(const char *raw_name, uint32_t addr, uint32_t len) {
    char path[32];
    path[0] = '/';
    int j = 1;
    for (int i = 0; raw_name[i] != '\0' && j < 30; i++) {
        char c = raw_name[i];
        if (c == '/' || c == '\\') {
            j = 1;
            continue;
        } /* Strip host directory path */
        path[j++] = (char)toupper((unsigned char)c);
    }
    path[j] = '\0';

    if (!SD_check_support() || !SD_FAT_initialize()) {
        e68Println("  [ERR] SD card init failed.");
        return;
    }

    FILE *f = fl_fopen(path, "wb");
    if (!f) {
        e68Print("  [ERR] Cannot open ");
        e68Println(path);
        return;
    }

    uint32_t written = (uint32_t)fl_fwrite((const void *)(uintptr_t)addr, 1, len, f);
    fl_fclose(f);

    e68Print("Saved 0x");
    print_hex32(written);
    e68Print(" bytes to SD:");
    e68Println(path);
}

static bool parse_rx_addr(const char *s, uint32_t *out) {
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X'))
        s += 2;
    else if (s[0] == '$')
        s++;
    if (*s == '\0') return false;

    uint32_t val = 0;
    while (*s != '\0' && *s != ' ' && *s != '\t') {
        char c = *s++;
        uint32_t nib;
        if (c >= '0' && c <= '9')
            nib = (uint32_t)(c - '0');
        else if (c >= 'a' && c <= 'f')
            nib = (uint32_t)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F')
            nib = (uint32_t)(c - 'A' + 10);
        else
            return false;
        val = (val << 4) | nib;
    }
    *out = val;
    return true;
}

void cmd_rx(char *args, bool auto_save_sd) {
    uint32_t addr = 0x00080000UL;
    while (*args == ' ' || *args == '\t')
        args++;
    if (*args != '\0') {
        if (!parse_rx_addr(args, &addr)) {
            e68Println("Usage: rx [addr]  or  rxs [addr]");
            return;
        }
    }

    e68Print("Waiting for E-Kermit transfer to 0x");
    print_hex32(addr);
    e68Println("");

    while ((*DUART_SRA_REG & 0x01U) != 0) {
        (void)*DUART_RBA_REG;
    }

    char fname[64];
    uint32_t bytes = kermit_receive(addr, fname, sizeof(fname));

    if (bytes == 0) {
        e68Println("Kermit transfer failed or empty.");
        return;
    }

    last_load_addr = addr;

    e68Print("\r\nReceived 0x");
    print_hex32(bytes);
    e68Print(" bytes at 0x");
    print_hex32(addr);
    e68Println("");

    if (auto_save_sd && fname[0] != '\0') {
        save_buffer_to_sd(fname, addr, bytes);
    }
}

#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <machine.h>
#include "easy68k/easy68k.h"
#include "term.h"
#include "cdefs.h"
#include "kermit.h"
#include "kermit_rx.h"

/* Place large E-Kermit sliding-window buffers safely in upper RAM */
static UCHAR o_buf[OBUFLEN + 8];
static UCHAR i_buf[OBUFLEN + 8];
static struct k_data k;
static struct k_response response;

static uint8_t *rx_start_ptr;
static uint8_t *rx_cur_ptr;

#define DUART_SRA_REG ((volatile uint8_t *)0x00F00003)
#define DUART_RBA_REG ((volatile uint8_t *)0x00F00007)
#define DUART_TBA_REG ((volatile uint8_t *)0x00F00007)

static int duart_rx_byte(void) {
    while ((*DUART_SRA_REG & 0x01U) == 0) { }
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
        c = (kd->parity) ? (UCHAR)(x & 0x7f) : (UCHAR)(x & 0xff);

        if (!flag && c != kd->r_soh)
            continue;

        if (c == kd->r_soh) {
            flag = 1;
            continue;
        } else if (c == kd->r_eom || c == '\012') {
            return n;
        } else {
            if (n++ > kd->r_maxlen)
                return 0;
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
    memcpy(rx_cur_ptr, s, (size_t)n);
    rx_cur_ptr += n;
    return X_OK;
}

static int closefile(struct k_data *kd, UCHAR c, int mode) {
    (void)kd; (void)c; (void)mode;
    return X_OK;
}

uint32_t kermit_receive(uint32_t dest_addr, char *filename_out, uint32_t max_name_len) {
    int status, rx_len;
    uint8_t *inbuf;
    short r_slot;

    rx_start_ptr = (uint8_t *)(uintptr_t)dest_addr;
    rx_cur_ptr   = rx_start_ptr;
    if (filename_out && max_name_len > 0) filename_out[0] = '\0';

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
    if (status != X_OK) {
        return 0;
    }

    while (status != X_DONE) {
        inbuf  = getrslot(&k, &r_slot);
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

void cmd_rx(char *args) {
    while (*args == ' ' || *args == '\t') args++;
    uint32_t addr = 0x00080000UL;
    if (*args != '\0') {
        if (!parse_hex(&args, &addr)) {
            e68Println("Usage: rx [addr]  (default 0x00080000)");
            return;
        }
    }

    e68Print("Waiting for E-Kermit transfer to 0x");
    print_hex32(addr);
    e68Println(" ...");
    
    while ((*DUART_SRA_REG & 0x01U) != 0) {
        (void)*DUART_RBA_REG;
    }

    char fname[64];
    uint32_t bytes = kermit_receive(addr, fname, sizeof(fname));

    if (bytes == 0) {
        e68Println("Kermit transfer failed or empty.");
        return;
    }

    e68Print("Received ");
    if (fname[0] != '\0') {
        e68Print(fname);
        e68Print(" (0x");
    } else {
        e68Print("(0x");
    }
    print_hex32(bytes);
    e68Print(" bytes) at 0x");
    print_hex32(addr);
    e68Println("");
    e68Println("Use 'save <FILE.BIN> <addr> +<byte_size>' to write to SD card.");
}

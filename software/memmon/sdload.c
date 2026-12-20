#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sdfat.h>
#include "easy68k/easy68k.h"
#include "bus.h"
#include "term.h"
#include "sdload.h"

#define DEFAULT_LOAD_ADDR 0x00028000UL
#define MAX_PATH_LEN      64

//extern uint8_t _start[]; /* Linker symbol at base of memmon in RAM */

static uint32_t detect_ram_top(void) {
    uint32_t sp;
    __asm__ volatile ("move.l %%sp, %0" : "=r"(sp));
    return (sp + 0xFFFFUL) & ~0xFFFFUL;
}

static bool sd_ready = false;

static bool ensure_sd_mounted(void) {
    if (sd_ready) return true;

    if (!SD_check_support()) {
        e68Println("SD card interface not detected.");
        return false;
    }

    if (!SD_FAT_initialize()) {
        e68Println("Failed to mount FAT filesystem on SD card.");
        return false;
    }

    sd_ready = true;
    return true;
}

bool load_sd_binary(const char *raw_name, uint32_t load_addr) {
    char path[MAX_PATH_LEN];
    size_t i = 0;
    if (*raw_name != '/') {
        path[i++] = '/';
    }
    while (*raw_name != '\0' && *raw_name != ' ' && *raw_name != '\t' && i < (MAX_PATH_LEN - 1)) {
        path[i++] = *raw_name++;
    }
    path[i] = '\0';

    uint32_t current_sp = 0;
    __asm__ volatile ("move.l %%sp, %0" : "=d"(current_sp));
    uint32_t ram_top = detect_ram_top();
    uint32_t safe_ceiling = (current_sp > 0x00020000UL) ? (current_sp - 0x4000UL) : 0x000F8000UL;
    if (load_addr < 0x00001000UL || load_addr >= safe_ceiling) {
        e68Print("Error: Load address must be between 0x00001000 and 0x");
        print_hex32(safe_ceiling);
        e68Print(", ram top = 0x");
        print_hex32(ram_top);
        e68Println("");
        return false;
    }

    if (!ensure_sd_mounted()) return false;

    void *file = fl_fopen(path, "r");
    if (!file) {
        e68Print("Open failed: ");
        e68Println(path);
        return false;
    }

    e68Print("Loading ");
    e68Print(path);
    e68Print(" to 0x");
    print_hex32(load_addr);
    e68Println("...");

    uint8_t *loadptr = (uint8_t *)(uintptr_t)load_addr;
    uint8_t *endptr  = (uint8_t *)(uintptr_t)safe_ceiling;
    int bytes_read   = 0;

    while (loadptr < endptr && (bytes_read = fl_fread(loadptr, 1, 512, file)) > 0) {
        loadptr += bytes_read;
    }
    fl_fclose(file);

    uint32_t total = (uint32_t)(uintptr_t)loadptr - load_addr;
    if (total == 0) {
        e68Println("Error: File is empty.");
        return false;
    }
    if (loadptr >= endptr && bytes_read > 0) {
        e68Println("Warning: Truncated at memmon RAM ceiling!");
    }

    flush_caches();

    e68Print("Loaded 0x");
    print_hex32(total);
    e68Print(" bytes (0x");
    print_hex32(load_addr);
    e68Print(" .. 0x");
    print_hex32(load_addr + total - 1);
    e68Println(")");
    return true;
}

void cmd_load(char *args) {
    char *p = skip_spaces(args);
    if (*p == '\0') {
        e68Println("Usage: load <filename> [hex_addr]  (default 0x00028000)");
        return;
    }

    const char *name_start = p;
    while (*p != '\0' && *p != ' ' && *p != '\t') {
        p++;
    }

    uint32_t load_addr = DEFAULT_LOAD_ADDR;
    p = skip_spaces(p);
    if (*p != '\0' && !parse_hex(&p, &load_addr)) {
        e68Println("Invalid hex load address.");
        return;
    }

    (void)load_sd_binary(name_start, load_addr);
}

void cmd_save(char *args) {
    char *p = skip_spaces(args);
    if (*p == '\0') {
        e68Println("Usage: save <filename> <start_addr> <end_addr | +len>");
        return;
    }

    char path[MAX_PATH_LEN];
    size_t i = 0;
    if (*p != '/') {
        path[i++] = '/';
    }
    while (*p != '\0' && *p != ' ' && *p != '\t' && i < (MAX_PATH_LEN - 1)) {
        path[i++] = *p++;
    }
    path[i] = '\0';

    uint32_t start_addr = 0;
    if (!parse_hex(&p, &start_addr)) {
        e68Println("Error: Missing or invalid start address.");
        return;
    }

    p = skip_spaces(p);
    bool is_len = false;
    if (*p == '+') {
        is_len = true;
        p++;
    }

    uint32_t second_val = 0;
    if (!parse_hex(&p, &second_val)) {
        e68Println("Error: Missing or invalid end address or +length.");
        return;
    }

    uint32_t byte_len = 0;
    if (is_len) {
        byte_len = second_val;
    } else {
        if (second_val < start_addr) {
            e68Println("Error: End address must be >= start address.");
            return;
        }
        byte_len = (second_val - start_addr) + 1UL;
    }

    if (byte_len == 0) {
        e68Println("Error: Byte length is 0.");
        return;
    }

    /* Probe entire range for Bus Errors before opening SD file */
    uint8_t dummy = 0;
    for (uint32_t off = 0; off < byte_len; off++) {
        if (!safe_read8(start_addr + off, &dummy)) {
            e68Print("[BUS ERROR] Unreadable memory at 0x");
            print_hex32(start_addr + off);
            e68Println("");
            return;
        }
    }

    if (!ensure_sd_mounted()) return;

    void *file = fl_fopen(path, "w");
    if (!file) {
        e68Print("Open for write failed: ");
        e68Println(path);
        return;
    }

    e68Print("Saving 0x");
    print_hex32(byte_len);
    e68Print(" bytes (0x");
    print_hex32(start_addr);
    e68Print(" .. 0x");
    print_hex32(start_addr + byte_len - 1UL);
    e68Print(") to ");
    e68Print(path);
    e68Println("...");

    /* Copy via small RAM staging buffer so ROM/I/O regions write cleanly */
    uint8_t chunk[512];
    uint32_t written = 0;
    bool ok = true;

    while (written < byte_len) {
        uint32_t n = byte_len - written;
        if (n > sizeof(chunk)) n = sizeof(chunk);

        for (uint32_t b = 0; b < n; b++) {
            (void)safe_read8(start_addr + written + b, &chunk[b]);
        }

        int w = fl_fwrite(chunk, 1, (int)n, file);
        if (w != (int)n) {
            ok = false;
            break;
        }
        written += n;
    }

    fl_fclose(file);

    if (!ok) {
        e68Println("Error: SD card write failed.");
        return;
    }

    e68Print("Saved ");
    print_hex32(written);
    e68Println(" (hex) bytes successfully.");
}
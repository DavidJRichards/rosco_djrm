#include "bus.h"
#include "easy68k/easy68k.h"

volatile bool bus_error_occurred = false;
uint32_t saved_berr_sp = 0;
uint32_t saved_berr_ret = 0;

extern void berr_handler(void);

__asm__(".text\n\t"
        ".align 2\n\t"
        "berr_handler:\n\t"
        "move.b #1, bus_error_occurred\n\t"
        "move.l saved_berr_sp, %sp\n\t"
        "move.l saved_berr_ret, -(%sp)\n\t"
        "rts\n\t");

uint32_t get_cacr(void) {
    uint32_t cacr;
    __asm__ volatile("movec %%cacr, %0" : "=d"(cacr));
    return cacr;
}

void set_cacr(uint32_t cacr) {
    __asm__ volatile("movec %0, %%cacr" : : "d"(cacr));
}

static inline uint32_t get_vbr(void) {
    uint32_t vbr;
    __asm__ volatile("movec %%vbr, %0" : "=d"(vbr));
    return vbr;
}

void toggle_data_cache(void) {
    uint32_t cacr = get_cacr();
    if (cacr & (1 << 8)) {
        cacr = (cacr & ~(1 << 8)) | (1 << 11);
        set_cacr(cacr);
        e68Println("68030 Data Cache: DISABLED & FLUSHED");
    } else {
        cacr |= (1 << 8) | (1 << 11);
        set_cacr(cacr);
        e68Println("68030 Data Cache: ENABLED");
    }
}

void flush_caches(void) {
    set_cacr(get_cacr() | (1 << 3) | (1 << 11));
    e68Println("68030 Instruction & Data Caches flushed.");
}

#define SAFE_READ_OP(instr, addr, out_ptr)                                                                             \
    do {                                                                                                               \
        uint32_t *vec2 = (uint32_t *)(get_vbr() + 0x08);                                                               \
        uint32_t orig_vec = *vec2;                                                                                     \
        bus_error_occurred = false;                                                                                    \
        __asm__ volatile("move.l %%sp, %[sp]\n\t"                                                                      \
                         "lea 1f(%%pc), %%a0\n\t"                                                                      \
                         "move.l %%a0, %[ret]\n\t"                                                                     \
                         "move.l %[isr], (%[vec])\n\t" instr " (%[a]), %[v]\n\t"                                       \
                         "1:\n\t"                                                                                      \
                         "move.l %[orig], (%[vec])\n\t"                                                                \
                         : [sp] "=m"(saved_berr_sp), [ret] "=m"(saved_berr_ret), [v] "=d"(*(out_ptr))                  \
                         : [isr] "r"((uint32_t)berr_handler), [vec] "a"(vec2), [a] "a"(addr), [orig] "r"(orig_vec)     \
                         : "a0", "memory");                                                                            \
        return !bus_error_occurred;                                                                                    \
    } while (0)

#define SAFE_WRITE_OP(instr, addr, val)                                                                                \
    do {                                                                                                               \
        uint32_t *vec2 = (uint32_t *)(get_vbr() + 0x08);                                                               \
        uint32_t orig_vec = *vec2;                                                                                     \
        bus_error_occurred = false;                                                                                    \
        __asm__ volatile(                                                                                              \
            "move.l %%sp, %[sp]\n\t"                                                                                   \
            "lea 1f(%%pc), %%a0\n\t"                                                                                   \
            "move.l %%a0, %[ret]\n\t"                                                                                  \
            "move.l %[isr], (%[vec])\n\t" instr " %[v], (%[a])\n\t"                                                    \
            "1:\n\t"                                                                                                   \
            "move.l %[orig], (%[vec])\n\t"                                                                             \
            : [sp] "=m"(saved_berr_sp), [ret] "=m"(saved_berr_ret)                                                     \
            : [isr] "r"((uint32_t)berr_handler), [vec] "a"(vec2), [a] "a"(addr), [v] "d"(val), [orig] "r"(orig_vec)    \
            : "a0", "memory");                                                                                         \
        return !bus_error_occurred;                                                                                    \
    } while (0)

bool safe_read8(uint32_t addr, uint8_t *out) {
    SAFE_READ_OP("move.b", addr, out);
}
bool safe_read16(uint32_t addr, uint16_t *out) {
    SAFE_READ_OP("move.w", addr, out);
}
bool safe_read32(uint32_t addr, uint32_t *out) {
    SAFE_READ_OP("move.l", addr, out);
}

bool safe_write8(uint32_t addr, uint8_t val) {
    SAFE_WRITE_OP("move.b", addr, val);
}
bool safe_write16(uint32_t addr, uint16_t val) {
    SAFE_WRITE_OP("move.w", addr, val);
}
bool safe_write32(uint32_t addr, uint32_t val) {
    SAFE_WRITE_OP("move.l", addr, val);
}

bool check_exp_board(void) {
    uint8_t dummy = 0;
    if (!safe_read8(0x00F00043, &dummy)) {
        e68Println("Expansion board not present (BERR at 0x00F00043).");
        return false;
    }
    return true;
}

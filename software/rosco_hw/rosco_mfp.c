#include "rosco_mfp.h"

bool rmfp_init(uint8_t vec_base) {
    EXP_MFP_IERA  = 0x00;
    EXP_MFP_IERB  = 0x00;
    EXP_MFP_IMRA  = 0x00;
    EXP_MFP_IMRB  = 0x00;
    EXP_MFP_IPRA  = 0x00;
    EXP_MFP_IPRB  = 0x00;
    EXP_MFP_ISRA  = 0x00;
    EXP_MFP_ISRB  = 0x00;

    EXP_MFP_TACR  = 0x00;
    EXP_MFP_TBCR  = 0x00;
    EXP_MFP_TCDCR = 0x00;

    uint8_t vr = (uint8_t)(vec_base & 0xF0U);
    EXP_MFP_VR = vr;

    return ((EXP_MFP_VR & 0xF0U) == vr);
}

void rmfp_gpio_set_dir(uint8_t ddr_mask) {
    EXP_MFP_DDR = ddr_mask;
}

uint8_t rmfp_gpio_read(void) {
    return EXP_MFP_GPDR;
}

void rmfp_gpio_write(uint8_t val) {
    EXP_MFP_GPDR = val;
}

void rmfp_timer_c_start(uint8_t prescale_bits, uint8_t count) {
    EXP_MFP_TCDCR = (uint8_t)(EXP_MFP_TCDCR & 0x0FU);
    EXP_MFP_TCDR  = count;
    EXP_MFP_TCDCR = (uint8_t)((EXP_MFP_TCDCR & 0x0FU) | ((prescale_bits & 0x07U) << 4));
}

uint8_t rmfp_timer_c_read(void) {
    return EXP_MFP_TCDR;
}

#ifndef ROSCO_MFP_H
#define ROSCO_MFP_H

#include <stdbool.h>
#include <stdint.h>

/* Expansion MC68901 MFP Base ($00F00061..$00F0008F, odd bytes, RS1..RS5 = A1..A5) */
#define EXP_MFP_BASE   0x00F00061UL

#define EXP_MFP_GPDR   (*(volatile uint8_t *)(EXP_MFP_BASE + 0x00)) /* RS=0: GPIO Data */
#define EXP_MFP_AER    (*(volatile uint8_t *)(EXP_MFP_BASE + 0x02)) /* RS=1: Active Edge */
#define EXP_MFP_DDR    (*(volatile uint8_t *)(EXP_MFP_BASE + 0x04)) /* RS=2: Data Direction */
#define EXP_MFP_IERA   (*(volatile uint8_t *)(EXP_MFP_BASE + 0x06)) /* RS=3: IRQ Enable A */
#define EXP_MFP_IERB   (*(volatile uint8_t *)(EXP_MFP_BASE + 0x08)) /* RS=4: IRQ Enable B */
#define EXP_MFP_IPRA   (*(volatile uint8_t *)(EXP_MFP_BASE + 0x0A)) /* RS=5: IRQ Pending A */
#define EXP_MFP_IPRB   (*(volatile uint8_t *)(EXP_MFP_BASE + 0x0C)) /* RS=6: IRQ Pending B */
#define EXP_MFP_ISRA   (*(volatile uint8_t *)(EXP_MFP_BASE + 0x0E)) /* RS=7: IRQ In-Service A */
#define EXP_MFP_ISRB   (*(volatile uint8_t *)(EXP_MFP_BASE + 0x10)) /* RS=8: IRQ In-Service B */
#define EXP_MFP_IMRA   (*(volatile uint8_t *)(EXP_MFP_BASE + 0x12)) /* RS=9: IRQ Mask A */
#define EXP_MFP_IMRB   (*(volatile uint8_t *)(EXP_MFP_BASE + 0x14)) /* RS=10: IRQ Mask B */
#define EXP_MFP_VR     (*(volatile uint8_t *)(EXP_MFP_BASE + 0x16)) /* RS=11: Vector Register */
#define EXP_MFP_TACR   (*(volatile uint8_t *)(EXP_MFP_BASE + 0x18)) /* RS=12: Timer A Control */
#define EXP_MFP_TBCR   (*(volatile uint8_t *)(EXP_MFP_BASE + 0x1A)) /* RS=13: Timer B Control */
#define EXP_MFP_TCDCR  (*(volatile uint8_t *)(EXP_MFP_BASE + 0x1C)) /* RS=14: Timers C/D Ctrl */
#define EXP_MFP_TADR   (*(volatile uint8_t *)(EXP_MFP_BASE + 0x1E)) /* RS=15: Timer A Data */
#define EXP_MFP_TBDR   (*(volatile uint8_t *)(EXP_MFP_BASE + 0x20)) /* RS=16: Timer B Data */
#define EXP_MFP_TCDR   (*(volatile uint8_t *)(EXP_MFP_BASE + 0x22)) /* RS=17: Timer C Data */
#define EXP_MFP_TDDR   (*(volatile uint8_t *)(EXP_MFP_BASE + 0x24)) /* RS=18: Timer D Data */
#define EXP_MFP_SCR    (*(volatile uint8_t *)(EXP_MFP_BASE + 0x26)) /* RS=19: Sync Char */
#define EXP_MFP_UCR    (*(volatile uint8_t *)(EXP_MFP_BASE + 0x28)) /* RS=20: USART Control */
#define EXP_MFP_RSR    (*(volatile uint8_t *)(EXP_MFP_BASE + 0x2A)) /* RS=21: Receiver Status */
#define EXP_MFP_TSR    (*(volatile uint8_t *)(EXP_MFP_BASE + 0x2C)) /* RS=22: Transmitter Status */
#define EXP_MFP_UDR    (*(volatile uint8_t *)(EXP_MFP_BASE + 0x2E)) /* RS=23: USART Data */

bool    rmfp_init(uint8_t vec_base);
void    rmfp_gpio_set_dir(uint8_t ddr_mask);
uint8_t rmfp_gpio_read(void);
void    rmfp_gpio_write(uint8_t val);
void    rmfp_timer_c_start(uint8_t prescale_bits, uint8_t count);
uint8_t rmfp_timer_c_read(void);

#endif

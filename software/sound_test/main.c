#include <stdint.h>
#include <stdbool.h>
#include <machine.h>
#include "xosera_m68k_api.h"

/* Place 32-byte (16-word) waveforms in upper Tile RAM (0x4F00..0x4F2F) */
#define WAVE_SQUARE_ADDR 0x0F00U
#define WAVE_TRI_ADDR 0x0F10U
#define WAVE_NOISE_ADDR 0x0F20U
#define WAVE_WORDS 16U

typedef struct {
    uint16_t period;
    uint8_t vol_l;
    uint8_t vol_r;
    uint8_t frames;
    uint16_t wave_addr;
} sfx_step_t;

static const sfx_step_t SFX_MOVE[] = {{1100, 0x45, 0x35, 2, WAVE_SQUARE_ADDR}, {0, 0, 0, 0, 0}};

static const sfx_step_t SFX_ROTATE[] = {
    {950, 0x35, 0x55, 2, WAVE_SQUARE_ADDR}, {720, 0x45, 0x60, 2, WAVE_SQUARE_ADDR}, {0, 0, 0, 0, 0}};

static const sfx_step_t SFX_DROP[] = {{2400, 0x70, 0x70, 2, WAVE_TRI_ADDR},
                                      {3600, 0x50, 0x50, 3, WAVE_TRI_ADDR},
                                      {4800, 0x25, 0x25, 2, WAVE_TRI_ADDR},
                                      {0, 0, 0, 0, 0}};

static const sfx_step_t SFX_CLEAR[] = {{1500, 0x60, 0x30, 4, WAVE_SQUARE_ADDR}, /* C5 */
                                       {1190, 0x30, 0x60, 4, WAVE_SQUARE_ADDR}, /* E5 */
                                       {1000, 0x60, 0x30, 4, WAVE_SQUARE_ADDR}, /* G5 */
                                       {750, 0x65, 0x65, 6, WAVE_SQUARE_ADDR},  /* C6 */
                                       {0, 0, 0, 0, 0}};

static const sfx_step_t SFX_TETRIS[] = {{1500, 0x65, 0x35, 3, WAVE_SQUARE_ADDR},
                                        {1190, 0x35, 0x65, 3, WAVE_SQUARE_ADDR},
                                        {1000, 0x65, 0x35, 3, WAVE_SQUARE_ADDR},
                                        {750, 0x70, 0x70, 4, WAVE_SQUARE_ADDR},
                                        {1000, 0x45, 0x65, 3, WAVE_SQUARE_ADDR},
                                        {750, 0x75, 0x75, 8, WAVE_SQUARE_ADDR},
                                        {0, 0, 0, 0, 0}};

static const sfx_step_t SFX_GAMEOVER[] = {{1330, 0x55, 0x55, 6, WAVE_TRI_ADDR},
                                          {1500, 0x50, 0x50, 6, WAVE_TRI_ADDR},
                                          {1680, 0x45, 0x45, 6, WAVE_TRI_ADDR},
                                          {2000, 0x40, 0x40, 12, WAVE_TRI_ADDR},
                                          {0, 0, 0, 0, 0}};

static const sfx_step_t *cur_seq = 0;
static uint8_t seq_idx = 0;
static uint8_t step_frames = 0;

static void upload_waveforms(void) {
    xv_prep();

    /* 1. 32-byte Square wave (8-bit signed samples packed 2 per 16-bit word) */
    xmem_setw_next_addr(XR_TILE_ADDR + WAVE_SQUARE_ADDR);
    for (int i = 0; i < 8; i++)
        xmem_setw_next(0x5050);
    for (int i = 0; i < 8; i++)
        xmem_setw_next(0xB0B0);

    /* 2. 32-byte Triangle wave */
    static const uint16_t tri_words[16] = {0x0010, 0x2030, 0x4050, 0x6070, 0x7060, 0x5040, 0x3020, 0x1000,
                                           0xF0E0, 0xD0C0, 0xB0A0, 0x9080, 0x8090, 0xA0B0, 0xC0D0, 0xE0F0};
    xmem_setw_next_addr(XR_TILE_ADDR + WAVE_TRI_ADDR);
    for (int i = 0; i < 16; i++)
        xmem_setw_next(tri_words[i]);
}

static void sound_init(void) {
    xv_prep();
    upload_waveforms();

    xreg_setw(AUD0_VOL, 0x0000);
    xreg_setw(AUD1_VOL, 0x0000);
    xreg_setw(AUD2_VOL, 0x0000);
    xreg_setw(AUD3_VOL, 0x0000);
    xreg_setw(AUD_CTRL, MAKE_AUD_CTRL(1));
}

static void sound_stop(void) {
    xv_prep();
    xreg_setw(AUD0_VOL, 0x0000);
    xreg_setw(AUD_CTRL, MAKE_AUD_CTRL(0));
}

static void trigger_sfx(const sfx_step_t *seq) {
    cur_seq = seq;
    seq_idx = 0;
    step_frames = 0;
}

static void sound_tick(void) {
    if (!cur_seq) return;

    xv_prep();
    if (step_frames == 0) {
        const sfx_step_t *st = &cur_seq[seq_idx];
        if (st->frames == 0) {
            xreg_setw(AUD0_VOL, 0x0000);
            cur_seq = 0;
            return;
        }
        xreg_setw(AUD0_START, st->wave_addr);
        xreg_setw(AUD0_LENGTH, MAKE_AUD_LENGTH(1, WAVE_WORDS - 1));
        xreg_setw(AUD0_PERIOD, MAKE_AUD_PERIOD(1, st->period));
        xreg_setw(AUD0_VOL, MAKE_AUD_VOL(st->vol_l, st->vol_r));
        step_frames = st->frames;
        seq_idx++;
    }
    step_frames--;
}

void kmain(void) {
    sound_init();
    xv_prep();

    mcPrintln("Xosera Stereo Audio Test:");
    mcPrintln("  [1] Move Blip");
    mcPrintln("  [2] Rotate Chirp");
    mcPrintln("  [3] Hard-Drop Thud");
    mcPrintln("  [4] Line Clear");
    mcPrintln("  [5] Tetris (4-Line) Fanfare");
    mcPrintln("  [6] Game Over Jingle");
    mcPrintln("  [Q] Quit");

    while (true) {
        xwait_not_vblank();
        xwait_vblank();
        sound_tick();

        if (mcCheckchar()) {
            char c = (char)mcReadchar();
            if (c == 'q' || c == 'Q') break;
            if (c == '1') {
                mcPrintln("-> Move");
                trigger_sfx(SFX_MOVE);
            }
            if (c == '2') {
                mcPrintln("-> Rotate");
                trigger_sfx(SFX_ROTATE);
            }
            if (c == '3') {
                mcPrintln("-> Drop");
                trigger_sfx(SFX_DROP);
            }
            if (c == '4') {
                mcPrintln("-> Clear");
                trigger_sfx(SFX_CLEAR);
            }
            if (c == '5') {
                mcPrintln("-> Tetris");
                trigger_sfx(SFX_TETRIS);
            }
            if (c == '6') {
                mcPrintln("-> GameOver");
                trigger_sfx(SFX_GAMEOVER);
            }
        }
    }

    sound_stop();
    mcPrintln("Audio stopped.");
}

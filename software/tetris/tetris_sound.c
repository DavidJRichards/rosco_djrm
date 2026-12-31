#include "tetris_sound.h"
#include <stdint.h>
#include "xosera_m68k_api.h"

/* Place 32-byte (16-word) waveforms in upper Tile RAM (0x4F00..0x4F1F) */
#define WAVE_SQUARE_ADDR 0x0F00U
#define WAVE_TRI_ADDR 0x0F10U
#define WAVE_WORDS 16U

/* Periods calibrated for 640x480 mode (25.125 MHz / 32 samples) */
#define N_REST 0
#define N_A2 7140
#define N_B2 6360
#define N_C3 6004
#define N_D3 5349
#define N_E3 4765
#define N_G3 4007
#define N_A3 3570
#define N_B3 3180
#define N_C4 3002
#define N_D4 2674
#define N_E4 2382
#define N_F4 2249
#define N_G4 2003
#define N_GS4 1891
#define N_A4 1785
#define N_B4 1590
#define N_C5 1501
#define N_D5 1337
#define N_E5 1191
#define N_F5 1124
#define N_G5 1002
#define N_A5 892

typedef struct {
    uint16_t period;
    uint8_t vol_l;
    uint8_t vol_r;
    uint8_t frames;
    uint16_t wave_addr;
} sfx_step_t;

typedef struct {
    uint16_t lead;
    uint16_t bass;
    uint8_t frames; /* Eighth note = 10 frames (~150 BPM @ 60 Hz) */
} music_step_t;

/* Korobeiniki (Tetris Type-A) full A + B theme loop */
static const music_step_t KOROBEINIKI[] = {/* Bar 1: E5 B4 C5 D5 C5 B4 */
                                           {N_E5, N_E3, 20},
                                           {N_B4, N_B3, 10},
                                           {N_C5, N_E3, 10},
                                           {N_D5, N_B3, 20},
                                           {N_C5, N_E3, 10},
                                           {N_B4, N_B3, 10},
                                           /* Bar 2: A4 A4 C5 E5 D5 C5 */
                                           {N_A4, N_A2, 20},
                                           {N_A4, N_E3, 10},
                                           {N_C5, N_A2, 10},
                                           {N_E5, N_E3, 20},
                                           {N_D5, N_A2, 10},
                                           {N_C5, N_E3, 10},
                                           /* Bar 3: B4 . C5 D5 E5 */
                                           {N_B4, N_E3, 30},
                                           {N_C5, N_B3, 10},
                                           {N_D5, N_E3, 20},
                                           {N_E5, N_B3, 20},
                                           /* Bar 4: C5 A4 A4 (rest) */
                                           {N_C5, N_A2, 20},
                                           {N_A4, N_E3, 20},
                                           {N_A4, N_A2, 20},
                                           {N_REST, N_REST, 20},

                                           /* Bar 5: (rest) D5 F5 A5 G5 F5 */
                                           {N_REST, N_D3, 10},
                                           {N_D5, N_A3, 20},
                                           {N_F5, N_D3, 10},
                                           {N_A5, N_A3, 20},
                                           {N_G5, N_D3, 10},
                                           {N_F5, N_A3, 10},
                                           /* Bar 6: E5 . C5 E5 D5 C5 */
                                           {N_E5, N_C3, 30},
                                           {N_C5, N_G3, 10},
                                           {N_E5, N_C3, 20},
                                           {N_D5, N_G3, 10},
                                           {N_C5, N_C3, 10},
                                           /* Bar 7: B4 B4 C5 D5 E5 */
                                           {N_B4, N_E3, 20},
                                           {N_B4, N_B3, 10},
                                           {N_C5, N_E3, 10},
                                           {N_D5, N_B3, 20},
                                           {N_E5, N_E3, 20},
                                           /* Bar 8: C5 A4 A4 (rest) */
                                           {N_C5, N_A2, 20},
                                           {N_A4, N_E3, 20},
                                           {N_A4, N_A2, 20},
                                           {N_REST, N_REST, 20},

                                           /* B-Section: E4 C4 D4 B3 C4 A3 GS4 B3 */
                                           {N_E4, N_A2, 40},
                                           {N_C4, N_E3, 40},
                                           {N_D4, N_B2, 40},
                                           {N_B3, N_E3, 40},
                                           {N_C4, N_A2, 40},
                                           {N_A3, N_E3, 40},
                                           {N_GS4, N_E3, 40},
                                           {N_B3, N_B3, 40},

                                           /* B-Section resolution: E4 C4 D4 B3 C4 E4 A4 GS4 */
                                           {N_E4, N_A2, 40},
                                           {N_C4, N_E3, 40},
                                           {N_D4, N_B2, 40},
                                           {N_B3, N_E3, 40},
                                           {N_C4, N_A2, 20},
                                           {N_E4, N_E3, 20},
                                           {N_A4, N_A2, 40},
                                           {N_GS4, N_E3, 40}};
#define MUSIC_LEN (sizeof(KOROBEINIKI) / sizeof(KOROBEINIKI[0]))

/* Sound effects on AUD0 (scaled for 640x480 25.125 MHz clock) */
static const sfx_step_t SEQ_MOVE[] = {{825, 0x55, 0x45, 1, WAVE_SQUARE_ADDR}, {0, 0, 0, 0, 0}};

static const sfx_step_t SEQ_ROTATE[] = {
    {710, 0x45, 0x65, 2, WAVE_SQUARE_ADDR}, {540, 0x55, 0x70, 2, WAVE_SQUARE_ADDR}, {0, 0, 0, 0, 0}};

static const sfx_step_t SEQ_DROP[] = {{1800, 0x78, 0x78, 2, WAVE_TRI_ADDR},
                                      {2700, 0x58, 0x58, 2, WAVE_TRI_ADDR},
                                      {3600, 0x30, 0x30, 2, WAVE_TRI_ADDR},
                                      {0, 0, 0, 0, 0}};

static const sfx_step_t SEQ_CLEAR[] = {{1125, 0x70, 0x40, 3, WAVE_SQUARE_ADDR},
                                       {890, 0x40, 0x70, 3, WAVE_SQUARE_ADDR},
                                       {750, 0x70, 0x40, 3, WAVE_SQUARE_ADDR},
                                       {560, 0x75, 0x75, 5, WAVE_SQUARE_ADDR},
                                       {0, 0, 0, 0, 0}};

static const sfx_step_t SEQ_TETRIS[] = {{1125, 0x75, 0x45, 3, WAVE_SQUARE_ADDR},
                                        {890, 0x45, 0x75, 3, WAVE_SQUARE_ADDR},
                                        {750, 0x75, 0x45, 3, WAVE_SQUARE_ADDR},
                                        {560, 0x7C, 0x7C, 4, WAVE_SQUARE_ADDR},
                                        {750, 0x55, 0x75, 3, WAVE_SQUARE_ADDR},
                                        {560, 0x7C, 0x7C, 7, WAVE_SQUARE_ADDR},
                                        {0, 0, 0, 0, 0}};

static const sfx_step_t SEQ_GAMEOVER[] = {{1000, 0x65, 0x65, 6, WAVE_TRI_ADDR},
                                          {1125, 0x60, 0x60, 6, WAVE_TRI_ADDR},
                                          {1260, 0x55, 0x55, 6, WAVE_TRI_ADDR},
                                          {1500, 0x50, 0x50, 12, WAVE_TRI_ADDR},
                                          {0, 0, 0, 0, 0}};

static const sfx_step_t SEQ_HOLD[] = {
    {975, 0x55, 0x55, 2, WAVE_TRI_ADDR}, {735, 0x55, 0x55, 2, WAVE_TRI_ADDR}, {0, 0, 0, 0, 0}};

static const sfx_step_t *const SEQUENCES[] = {SEQ_MOVE,   SEQ_ROTATE,   SEQ_DROP, SEQ_CLEAR,
                                              SEQ_TETRIS, SEQ_GAMEOVER, SEQ_HOLD};

static const sfx_step_t *cur_seq = 0;
static uint8_t seq_idx = 0;
static uint8_t step_frames = 0;

static uint16_t music_idx = 0;
static uint8_t music_frames = 0;
static bool music_active = false;
static bool music_enabled = true;
static bool is_muted = false;

static void upload_waveforms(void) {
    xv_prep();

    xmem_setw_next_addr(XR_TILE_ADDR + WAVE_SQUARE_ADDR);
    for (int i = 0; i < 8; i++)
        xmem_setw_next(0x5050);
    for (int i = 0; i < 8; i++)
        xmem_setw_next(0xB0B0);

    static const uint16_t tri_words[16] = {0x0010, 0x2030, 0x4050, 0x6070, 0x7060, 0x5040, 0x3020, 0x1000,
                                           0xF0E0, 0xD0C0, 0xB0A0, 0x9080, 0x8090, 0xA0B0, 0xC0D0, 0xE0F0};
    xmem_setw_next_addr(XR_TILE_ADDR + WAVE_TRI_ADDR);
    for (int i = 0; i < 16; i++)
        xmem_setw_next(tri_words[i]);
}

static void silence_music_channels(void) {
    xv_prep();
    xreg_setw(AUD1_VOL, 0x0000);
    xreg_setw(AUD2_VOL, 0x0000);
    music_active = false;
}

void sound_init(void) {
    xv_prep();
    upload_waveforms();

    xreg_setw(AUD0_VOL, 0x0000);
    xreg_setw(AUD1_VOL, 0x0000);
    xreg_setw(AUD2_VOL, 0x0000);
    xreg_setw(AUD3_VOL, 0x0000);
    xreg_setw(AUD_CTRL, MAKE_AUD_CTRL(1));

    is_muted = false;
    music_enabled = true;
    cur_seq = 0;
    music_idx = 0;
    music_frames = 0;
    music_active = false;
}

void sound_play(sfx_id_t id) {
    if (is_muted) return;
    cur_seq = SEQUENCES[id];
    seq_idx = 0;
    step_frames = 0;
}

static void tick_sfx(void) {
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

static void tick_music(bool paused, bool game_over) {
    if (is_muted || !music_enabled || paused || game_over) {
        if (music_active) {
            silence_music_channels();
        }
        if (game_over) {
            music_idx = 0;
            music_frames = 0;
        }
        return;
    }

    xv_prep();
    if (music_frames == 0) {
        const music_step_t *m = &KOROBEINIKI[music_idx];

        if (m->lead == N_REST) {
            xreg_setw(AUD1_VOL, 0x0000);
        } else {
            xreg_setw(AUD1_START, WAVE_SQUARE_ADDR);
            xreg_setw(AUD1_LENGTH, MAKE_AUD_LENGTH(1, WAVE_WORDS - 1));
            xreg_setw(AUD1_PERIOD, MAKE_AUD_PERIOD(1, m->lead));
            xreg_setw(AUD1_VOL, MAKE_AUD_VOL(0x28, 0x18));
        }

        if (m->bass == N_REST) {
            xreg_setw(AUD2_VOL, 0x0000);
        } else {
            xreg_setw(AUD2_START, WAVE_TRI_ADDR);
            xreg_setw(AUD2_LENGTH, MAKE_AUD_LENGTH(1, WAVE_WORDS - 1));
            xreg_setw(AUD2_PERIOD, MAKE_AUD_PERIOD(1, m->bass));
            xreg_setw(AUD2_VOL, MAKE_AUD_VOL(0x18, 0x28));
        }

        music_active = true;
        music_frames = m->frames;
        music_idx = (uint16_t)((music_idx + 1U) % MUSIC_LEN);
    } else if (music_frames == 2) {
        /* Brief 2-frame articulation gap so repeated notes (e.g. A4-A4) re-attack cleanly */
        xreg_setw(AUD1_VOL, 0x0000);
    }

    music_frames--;
}

void sound_tick(bool paused, bool game_over) {
    if (is_muted) return;
    tick_sfx();
    tick_music(paused, game_over);
}

void sound_set_muted(bool muted) {
    is_muted = muted;
    if (is_muted) {
        xv_prep();
        xreg_setw(AUD0_VOL, 0x0000);
        silence_music_channels();
        cur_seq = 0;
    }
}

bool sound_is_muted(void) {
    return is_muted;
}

void sound_set_music(bool enabled) {
    music_enabled = enabled;
    if (!music_enabled) {
        silence_music_channels();
    }
}

bool sound_is_music_enabled(void) {
    return music_enabled;
}

void sound_shutdown(void) {
    xv_prep();
    xreg_setw(AUD0_VOL, 0x0000);
    xreg_setw(AUD1_VOL, 0x0000);
    xreg_setw(AUD2_VOL, 0x0000);
    xreg_setw(AUD3_VOL, 0x0000);
    xreg_setw(AUD_CTRL, MAKE_AUD_CTRL(0));
}

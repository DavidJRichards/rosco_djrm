#ifndef KALEIDO_HUD_H
#define KALEIDO_HUD_H

#include <stdint.h>
#include <stdbool.h>

typedef struct {
    bool        show_hud;
    bool        bead_mode;
    uint8_t     sym_mode;    /* 0 = 6-pt, 1 = 8-pt, 2 = 12-pt */
    bool        auto_spin;
    int         angle_384;   /* 0..383 */
    int         u_center;    /* 0..319 */
    int         v_center;    /* 0..239 */
    int32_t     zoom_fp;     /* 16.16 fixed-point */
    const char *src_name;    /* e.g. "FLAMM.XRA" or "BEADS" */
} kaleido_hud_state_t;

void hud_init(void);
void hud_render(uint8_t *full_fb, const uint8_t *tex_buf, int scr_w, int scr_h,
                const kaleido_hud_state_t *st);

#endif /* KALEIDO_HUD_H */

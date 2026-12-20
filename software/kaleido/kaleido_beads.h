#ifndef KALEIDO_BEADS_H
#define KALEIDO_BEADS_H

#include <stdint.h>
#include <stdbool.h>

void beads_init(void);
void beads_upload_palette(void);
void beads_step(int angle_384, int shake_dx, int shake_dy);
void beads_render_to_tex(uint8_t *tex_buf, int scr_w, int scr_h);

#endif /* KALEIDO_BEADS_H */

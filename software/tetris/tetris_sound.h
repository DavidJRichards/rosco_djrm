#ifndef TETRIS_SOUND_H
#define TETRIS_SOUND_H

#include <stdbool.h>

typedef enum {
    SFX_ID_MOVE = 0,
    SFX_ID_ROTATE,
    SFX_ID_DROP,
    SFX_ID_CLEAR,
    SFX_ID_TETRIS,
    SFX_ID_GAMEOVER,
    SFX_ID_HOLD
} sfx_id_t;

void sound_init(void);
void sound_play(sfx_id_t id);
void sound_tick(bool paused, bool game_over);
void sound_set_muted(bool muted);
bool sound_is_muted(void);
void sound_set_music(bool enabled);
bool sound_is_music_enabled(void);
void sound_shutdown(void);

#endif /* TETRIS_SOUND_H */

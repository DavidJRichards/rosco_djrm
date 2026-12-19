#ifndef TETRIS_GAME_H
#define TETRIS_GAME_H

#include <stdint.h>
#include <stdbool.h>

#define BOARD_W 10
#define BOARD_H 20

typedef enum {
    PIECE_NONE = 0,
    PIECE_I,
    PIECE_O,
    PIECE_T,
    PIECE_S,
    PIECE_Z,
    PIECE_J,
    PIECE_L,
    PIECE_COUNT
} piece_type_t;

typedef struct {
    uint8_t      board[BOARD_H][BOARD_W]; /* 0 = empty, 1..7 = piece_type_t */
    piece_type_t cur_type;
    int8_t       cur_rot;                 /* 0..3 */
    int8_t       cur_x;
    int8_t       cur_y;
    int8_t       ghost_y;

    piece_type_t next_type;
    piece_type_t hold_type;
    bool         hold_used;

    piece_type_t bag[7];
    uint8_t      bag_idx;
    uint32_t     rng_state;

    uint32_t     score;
    uint16_t     lines;
    uint8_t      level;
    uint16_t     drop_timer;
    uint16_t     lock_timer;

    bool         paused;
    bool         game_over;
    bool         dirty_board;
    bool         dirty_hud;
    
    int8_t  last_clear_row;
    uint8_t clear_flash_timer;

} tetris_t;

void tetris_init(tetris_t *g, uint32_t seed);
void tetris_tick(tetris_t *g);
bool tetris_move(tetris_t *g, int8_t dx, int8_t dy);
bool tetris_move_to_col(tetris_t *g, int8_t target_col);
bool tetris_rotate(tetris_t *g, int8_t dir);
void tetris_hard_drop(tetris_t *g);
void tetris_hold(tetris_t *g);
void tetris_get_cells(piece_type_t type, int8_t rot, int8_t out_xy[4][2]);

#endif /* TETRIS_GAME_H */

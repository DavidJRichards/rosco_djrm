#include "tetris_game.h"
#include <string.h>

/* 4x4 rotation states for pieces 1..7 (I, O, T, S, Z, J, L) */
static const int8_t SHAPES[8][4][4][2] = {{{{0, 0}, {0, 0}, {0, 0}, {0, 0}},
                                           {{0, 0}, {0, 0}, {0, 0}, {0, 0}},
                                           {{0, 0}, {0, 0}, {0, 0}, {0, 0}},
                                           {{0, 0}, {0, 0}, {0, 0}, {0, 0}}},
                                          /* PIECE_I */
                                          {{{0, 1}, {1, 1}, {2, 1}, {3, 1}},
                                           {{2, 0}, {2, 1}, {2, 2}, {2, 3}},
                                           {{0, 2}, {1, 2}, {2, 2}, {3, 2}},
                                           {{1, 0}, {1, 1}, {1, 2}, {1, 3}}},
                                          /* PIECE_O */
                                          {{{1, 0}, {2, 0}, {1, 1}, {2, 1}},
                                           {{1, 0}, {2, 0}, {1, 1}, {2, 1}},
                                           {{1, 0}, {2, 0}, {1, 1}, {2, 1}},
                                           {{1, 0}, {2, 0}, {1, 1}, {2, 1}}},
                                          /* PIECE_T */
                                          {{{1, 0}, {0, 1}, {1, 1}, {2, 1}},
                                           {{1, 0}, {1, 1}, {2, 1}, {1, 2}},
                                           {{0, 1}, {1, 1}, {2, 1}, {1, 2}},
                                           {{1, 0}, {0, 1}, {1, 1}, {1, 2}}},
                                          /* PIECE_S */
                                          {{{1, 0}, {2, 0}, {0, 1}, {1, 1}},
                                           {{1, 0}, {1, 1}, {2, 1}, {2, 2}},
                                           {{1, 1}, {2, 1}, {0, 2}, {1, 2}},
                                           {{0, 0}, {0, 1}, {1, 1}, {1, 2}}},
                                          /* PIECE_Z */
                                          {{{0, 0}, {1, 0}, {1, 1}, {2, 1}},
                                           {{2, 0}, {1, 1}, {2, 1}, {1, 2}},
                                           {{0, 1}, {1, 1}, {1, 2}, {2, 2}},
                                           {{1, 0}, {0, 1}, {1, 1}, {0, 2}}},
                                          /* PIECE_J */
                                          {{{0, 0}, {0, 1}, {1, 1}, {2, 1}},
                                           {{1, 0}, {2, 0}, {1, 1}, {1, 2}},
                                           {{0, 1}, {1, 1}, {2, 1}, {2, 2}},
                                           {{1, 0}, {1, 1}, {0, 2}, {1, 2}}},
                                          /* PIECE_L */
                                          {{{2, 0}, {0, 1}, {1, 1}, {2, 1}},
                                           {{1, 0}, {1, 1}, {1, 2}, {2, 2}},
                                           {{0, 1}, {1, 1}, {2, 1}, {0, 2}},
                                           {{0, 0}, {1, 0}, {1, 1}, {1, 2}}}};

void tetris_get_cells(piece_type_t type, int8_t rot, int8_t out_xy[4][2]) {
    uint8_t r = (uint8_t)rot & 3U;
    for (int i = 0; i < 4; i++) {
        out_xy[i][0] = SHAPES[type][r][i][0];
        out_xy[i][1] = SHAPES[type][r][i][1];
    }
}

static uint32_t rng_next(tetris_t *g) {
    uint32_t x = g->rng_state ? g->rng_state : 0x12345678UL;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    g->rng_state = x;
    return x;
}

static void refill_bag(tetris_t *g) {
    for (int i = 0; i < 7; i++) {
        g->bag[i] = (piece_type_t)(i + 1);
    }
    for (int i = 6; i > 0; i--) {
        int j = (int)(rng_next(g) % (uint32_t)(i + 1));
        piece_type_t tmp = g->bag[i];
        g->bag[i] = g->bag[j];
        g->bag[j] = tmp;
    }
    g->bag_idx = 0;
}

static piece_type_t draw_piece(tetris_t *g) {
    if (g->bag_idx >= 7) {
        refill_bag(g);
    }
    return g->bag[g->bag_idx++];
}

static bool fits(const tetris_t *g, piece_type_t type, int8_t rot, int8_t px, int8_t py) {
    int8_t cells[4][2];
    tetris_get_cells(type, rot, cells);
    for (int i = 0; i < 4; i++) {
        int nx = px + cells[i][0];
        int ny = py + cells[i][1];
        if (nx < 0 || nx >= BOARD_W || ny >= BOARD_H) {
            return false;
        }
        if (ny >= 0 && g->board[ny][nx] != 0) {
            return false;
        }
    }
    return true;
}

static void update_ghost(tetris_t *g) {
    int8_t gy = g->cur_y;
    while (fits(g, g->cur_type, g->cur_rot, g->cur_x, (int8_t)(gy + 1))) {
        gy++;
    }
    g->ghost_y = gy;
}

static void spawn_piece(tetris_t *g, piece_type_t type) {
    g->cur_type = type;
    g->cur_rot = 0;
    g->cur_x = 3;
    g->cur_y = 0;
    g->lock_timer = 0;
    g->drop_timer = 0;
    g->dirty_board = true;
    g->dirty_hud = true;

    if (!fits(g, g->cur_type, g->cur_rot, g->cur_x, g->cur_y)) {
        g->game_over = true;
    } else {
        update_ghost(g);
    }
}

static void lock_and_clear(tetris_t *g) {
    int8_t cells[4][2];
    tetris_get_cells(g->cur_type, g->cur_rot, cells);
    for (int i = 0; i < 4; i++) {
        int nx = g->cur_x + cells[i][0];
        int ny = g->cur_y + cells[i][1];
        if (ny >= 0 && ny < BOARD_H && nx >= 0 && nx < BOARD_W) {
            g->board[ny][nx] = (uint8_t)g->cur_type;
        }
    }

    int cleared = 0;
    for (int y = BOARD_H - 1; y >= 0; y--) {
        bool full = true;
        for (int x = 0; x < BOARD_W; x++) {
            if (g->board[y][x] == 0) {
                full = false;
                break;
            }
        }
        if (full) {
            g->last_clear_row = (int8_t)y;
            g->clear_flash_timer = 10;
            cleared++;
            for (int yy = y; yy > 0; yy--) {
                memcpy(g->board[yy], g->board[yy - 1], BOARD_W);
            }
            memset(g->board[0], 0, BOARD_W);
            y++; /* Re-check shifted row */
        }
    }

    if (cleared > 0) {
        static const uint16_t line_pts[5] = {0, 100, 300, 500, 800};
        g->score += (uint32_t)line_pts[cleared] * (uint32_t)g->level;
        g->lines = (uint16_t)(g->lines + cleared);
        g->level = (uint8_t)(1 + (g->lines / 10));
    }

    g->hold_used = false;
    piece_type_t next = g->next_type;
    g->next_type = draw_piece(g);
    spawn_piece(g, next);
}

void tetris_init(tetris_t *g, uint32_t seed) {
    memset(g, 0, sizeof(*g));
    g->rng_state = seed ? seed : 0x5A17C0DEUL;
    g->level = 1;
    g->bag_idx = 7;
    g->next_type = draw_piece(g);
    spawn_piece(g, draw_piece(g));
}

bool tetris_move(tetris_t *g, int8_t dx, int8_t dy) {
    if (g->paused || g->game_over) return false;
    int8_t nx = (int8_t)(g->cur_x + dx);
    int8_t ny = (int8_t)(g->cur_y + dy);
    if (fits(g, g->cur_type, g->cur_rot, nx, ny)) {
        g->cur_x = nx;
        g->cur_y = ny;
        if (dx != 0) {
            update_ghost(g);
        }
        g->dirty_board = true;
        return true;
    }
    return false;
}

bool tetris_move_to_col(tetris_t *g, int8_t target_col) {
    if (g->paused || g->game_over) return false;
    bool moved = false;
    while (g->cur_x < target_col && tetris_move(g, 1, 0))
        moved = true;
    while (g->cur_x > target_col && tetris_move(g, -1, 0))
        moved = true;
    return moved;
}

bool tetris_rotate(tetris_t *g, int8_t dir) {
    if (g->paused || g->game_over) return false;
    int8_t nrot = (int8_t)((g->cur_rot + dir) & 3);
    /* Simple wall-kick offsets: center, left 1, right 1, left 2, right 2, up 1 */
    static const int8_t kicks[6][2] = {{0, 0}, {-1, 0}, {1, 0}, {-2, 0}, {2, 0}, {0, -1}};
    for (int i = 0; i < 6; i++) {
        int8_t kx = (int8_t)(g->cur_x + kicks[i][0]);
        int8_t ky = (int8_t)(g->cur_y + kicks[i][1]);
        if (fits(g, g->cur_type, nrot, kx, ky)) {
            g->cur_rot = nrot;
            g->cur_x = kx;
            g->cur_y = ky;
            update_ghost(g);
            g->dirty_board = true;
            return true;
        }
    }
    return false;
}

void tetris_hard_drop(tetris_t *g) {
    if (g->paused || g->game_over) return;
    int dropped = g->ghost_y - g->cur_y;
    if (dropped > 0) {
        g->score += (uint32_t)(dropped * 2);
        g->cur_y = g->ghost_y;
    }
    lock_and_clear(g);
}

void tetris_hold(tetris_t *g) {
    if (g->paused || g->game_over || g->hold_used) return;
    piece_type_t old_hold = g->hold_type;
    g->hold_type = g->cur_type;
    g->hold_used = true;
    if (old_hold == PIECE_NONE) {
        piece_type_t next = g->next_type;
        g->next_type = draw_piece(g);
        spawn_piece(g, next);
    } else {
        spawn_piece(g, old_hold);
    }
}

void tetris_tick(tetris_t *g) {
    if (g->paused || g->game_over) return;

    if (g->clear_flash_timer > 0) {
        g->clear_flash_timer--;
    }

    /* Gravity speed increases with level (48 frames at L1 -> min 4 frames) */
    uint16_t interval = (g->level >= 12) ? 4U : (uint16_t)(48U - (g->level - 1U) * 4U);
    g->drop_timer++;

    if (g->drop_timer >= interval) {
        g->drop_timer = 0;
        if (!tetris_move(g, 0, 1)) {
            g->lock_timer++;
            if (g->lock_timer >= 2) {
                lock_and_clear(g);
            }
        } else {
            g->lock_timer = 0;
        }
    }
}

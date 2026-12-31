#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <machine.h>
#include "xosera_m68k_api.h"
#include "xclock_gfx.h"
#include "ikbd_mouse.h"
#include "tetris_game.h"
#include "tetris_copper.h"
#include "tetris_sound.h"

/* Playfield geometry (10x20 cells @ 10x10 px each = 100x200 px) */
#define CELL_SZ 10
#define WELL_X 100
#define WELL_Y 20
#define WELL_W (BOARD_W * CELL_SZ)
#define WELL_H (BOARD_H * CELL_SZ)

/* Left HUD (Hold box) & Right HUD (Next box, Score, Buttons) */
#define HOLD_X 36
#define HOLD_Y 34
#define NEXT_X 220
#define NEXT_Y 34

#define BTN_X 216
#define BTN_W 68
#define BTN_H 14
#define BTN_HOLD_Y 154
#define BTN_PAUSE_Y 172
#define BTN_NEW_Y 190
#define BTN_QUIT_Y 208

static const uint8_t PIECE_COLORS[PIECE_COUNT] = {
    COL_BLACK,   /* NONE */
    COL_CYAN,    /* I */
    COL_YELLOW,  /* O */
    COL_MAGENTA, /* T */
    COL_GREEN,   /* S */
    COL_RED,     /* Z */
    COL_BLUE,    /* J */
    COL_WHITE    /* L */
};

static const uint8_t pointer_8x8[8][8] = {{1, 2, 0, 0, 0, 0, 0, 0}, {1, 1, 2, 0, 0, 0, 0, 0}, {1, 1, 1, 2, 0, 0, 0, 0},
                                          {1, 1, 1, 1, 2, 0, 0, 0}, {1, 1, 1, 1, 1, 2, 0, 0}, {1, 1, 1, 2, 2, 0, 0, 0},
                                          {1, 2, 1, 2, 0, 0, 0, 0}, {2, 0, 0, 2, 0, 0, 0, 0}};

static void draw_cursor(int x, int y) {
    for (int dy = 0; dy < 8; dy++) {
        int py = y + dy;
        if ((unsigned)py >= GFX_H) continue;
        for (int dx = 0; dx < 8; dx++) {
            int px = x + dx;
            if ((unsigned)px >= GFX_W) continue;
            uint8_t p = pointer_8x8[dy][dx];
            if (p == 1)
                gfx_pset(px, py, COL_WHITE);
            else if (p == 2)
                gfx_pset(px, py, COL_BLACK);
        }
    }
}

static void draw_block(int px, int py, uint8_t col) {
    gfx_fill_rect(px + 1, py + 1, CELL_SZ - 2, CELL_SZ - 2, col);
    gfx_draw_rect(px, py, CELL_SZ, CELL_SZ, COL_WHITE);
}

static void draw_mini_piece(int box_x, int box_y, piece_type_t type) {
    gfx_fill_rect(box_x, box_y, 40, 40, COL_BLACK);
    gfx_draw_rect(box_x - 1, box_y - 1, 42, 42, COL_CYAN);
    if (type == PIECE_NONE) return;

    int8_t cells[4][2];
    tetris_get_cells(type, 0, cells);
    uint8_t col = PIECE_COLORS[type];
    for (int i = 0; i < 4; i++) {
        draw_block(box_x + cells[i][0] * CELL_SZ, box_y + cells[i][1] * CELL_SZ, col);
    }
}

static void draw_button(int y, const char *label, uint8_t bg) {
    gfx_fill_rect(BTN_X, y, BTN_W, BTN_H, bg);
    gfx_draw_rect(BTN_X, y, BTN_W, BTN_H, COL_WHITE);
    gfx_draw_str_5x7(BTN_X + 8, y + 4, label, COL_WHITE, 0xFF, 1);
}

static bool point_in_rect(int px, int py, int rx, int ry, int rw, int rh) {
    return (px >= rx && px < rx + rw && py >= ry && py < ry + rh);
}

static void draw_static_chrome(void) {
    gfx_clear(COL_NAVY);
    gfx_draw_str_5x7(124, 6, "ROSCO TETRIS", COL_YELLOW, 0xFF, 1);

    /* Well frame */
    gfx_draw_rect(WELL_X - 2, WELL_Y - 2, WELL_W + 4, WELL_H + 4, COL_WHITE);
    gfx_draw_rect(WELL_X - 1, WELL_Y - 1, WELL_W + 2, WELL_H + 2, COL_CYAN);

    /* Hold & Next labels */
    gfx_draw_str_5x7(HOLD_X + 6, HOLD_Y - 11, "HOLD", COL_YELLOW, 0xFF, 1);
    gfx_draw_str_5x7(NEXT_X + 6, NEXT_Y - 11, "NEXT", COL_YELLOW, 0xFF, 1);

    /* Mouse-clickable buttons */
    draw_button(BTN_HOLD_Y, "HOLD [C]", COL_BLUE);
    draw_button(BTN_PAUSE_Y, "PAUSE[P]", COL_BLUE);
    draw_button(BTN_NEW_Y, "NEW  [R]", COL_GREEN);
    draw_button(BTN_QUIT_Y, "QUIT [Q]", COL_RED);
}

static void render_hud(const tetris_t *g) {
    char buf[24];
    draw_mini_piece(HOLD_X, HOLD_Y, g->hold_type);
    draw_mini_piece(NEXT_X, NEXT_Y, g->next_type);

    gfx_fill_rect(216, 84, 84, 62, COL_NAVY);
    gfx_draw_str_5x7(216, 84, "SCORE", COL_CYAN, 0xFF, 1);
    snprintf(buf, sizeof(buf), "%06lu", (unsigned long)g->score);
    gfx_draw_str_5x7(216, 94, buf, COL_WHITE, 0xFF, 1);

    gfx_draw_str_5x7(216, 108, "LINES", COL_CYAN, 0xFF, 1);
    snprintf(buf, sizeof(buf), "%03u", (unsigned)g->lines);
    gfx_draw_str_5x7(216, 118, buf, COL_WHITE, 0xFF, 1);

    gfx_draw_str_5x7(216, 130, "LEVEL", COL_CYAN, 0xFF, 1);
    snprintf(buf, sizeof(buf), "%02u", (unsigned)g->level);
    gfx_draw_str_5x7(216, 140, buf, COL_YELLOW, 0xFF, 1);

    gfx_save_rect(HOLD_X - 1, HOLD_Y - 1, 42, 42);
    gfx_save_rect(NEXT_X - 1, NEXT_Y - 1, 42, 42);
    gfx_save_rect(216, 84, 84, 62);
}

static void render_board(const tetris_t *g) {
    gfx_fill_rect(WELL_X, WELL_Y, WELL_W, WELL_H, COL_BLACK);

    /* Locked blocks */
    for (int y = 0; y < BOARD_H; y++) {
        for (int x = 0; x < BOARD_W; x++) {
            uint8_t cell = g->board[y][x];
            if (cell != 0) {
                draw_block(WELL_X + x * CELL_SZ, WELL_Y + y * CELL_SZ, PIECE_COLORS[cell]);
            }
        }
    }

    if (!g->game_over && g->cur_type != PIECE_NONE) {
        int8_t cells[4][2];
        tetris_get_cells(g->cur_type, g->cur_rot, cells);
        uint8_t col = PIECE_COLORS[g->cur_type];

        /* Ghost landing outline */
        for (int i = 0; i < 4; i++) {
            int gx = g->cur_x + cells[i][0];
            int gy = g->ghost_y + cells[i][1];
            if (gy >= 0 && gy < BOARD_H) {
                gfx_draw_rect(WELL_X + gx * CELL_SZ + 1, WELL_Y + gy * CELL_SZ + 1, CELL_SZ - 2, CELL_SZ - 2, col);
            }
        }

        /* Active piece */
        for (int i = 0; i < 4; i++) {
            int px = g->cur_x + cells[i][0];
            int py = g->cur_y + cells[i][1];
            if (py >= 0 && py < BOARD_H) {
                draw_block(WELL_X + px * CELL_SZ, WELL_Y + py * CELL_SZ, col);
            }
        }
    }

    if (g->paused) {
        gfx_fill_rect(WELL_X + 14, WELL_Y + 86, 72, 22, COL_NAVY);
        gfx_draw_rect(WELL_X + 14, WELL_Y + 86, 72, 22, COL_YELLOW);
        gfx_draw_str_5x7(WELL_X + 30, WELL_Y + 93, "PAUSED", COL_YELLOW, 0xFF, 1);
    } else if (g->game_over) {
        gfx_fill_rect(WELL_X + 8, WELL_Y + 82, 84, 30, COL_RED);
        gfx_draw_rect(WELL_X + 8, WELL_Y + 82, 84, 30, COL_WHITE);
        gfx_draw_str_5x7(WELL_X + 18, WELL_Y + 88, "GAME OVER", COL_WHITE, 0xFF, 1);
        gfx_draw_str_5x7(WELL_X + 14, WELL_Y + 100, "PRESS R/NEW", COL_YELLOW, 0xFF, 1);
    }

    gfx_save_rect(WELL_X, WELL_Y, WELL_W, WELL_H);
}

static void handle_keyboard(tetris_t *g, bool *quit, uint32_t *seed_acc) {
    while (mcCheckchar()) {
        char c = (char)mcReadchar();
        *seed_acc = (*seed_acc * 1103515245UL) + (uint8_t)c;

        if (c == 0x1B) {
            if (mcCheckchar()) {
                char c2 = (char)mcReadchar();
                if (c2 == '[' && mcCheckchar()) {
                    char c3 = (char)mcReadchar();
                    if (c3 == 'D' && tetris_move(g, -1, 0))
                        sound_play(SFX_ID_MOVE);
                    else if (c3 == 'C' && tetris_move(g, 1, 0))
                        sound_play(SFX_ID_MOVE);
                    else if (c3 == 'A' && tetris_rotate(g, 1))
                        sound_play(SFX_ID_ROTATE);
                    else if (c3 == 'B') {
                        if (tetris_move(g, 0, 1)) {
                            g->score += 1;
                            g->dirty_hud = true;
                        }
                    }
                }
            }
            continue;
        }

        if (c == 'q' || c == 'Q') {
            *quit = true;
            return;
        }
        if (c == 'm' || c == 'M') {
            sound_set_muted(!sound_is_muted());
        }
        if (c == 'b' || c == 'B') {
            sound_set_music(!sound_is_music_enabled());
        }
        if (c == 'p' || c == 'P') {
            g->paused = !g->paused;
            g->dirty_board = true;
        }
        if (c == 'r' || c == 'R') {
            tetris_init(g, *seed_acc);
        }
        if ((c == 'a' || c == 'A') && tetris_move(g, -1, 0)) {
            sound_play(SFX_ID_MOVE);
        }
        if ((c == 'd' || c == 'D') && tetris_move(g, 1, 0)) {
            sound_play(SFX_ID_MOVE);
        }
        if ((c == 'w' || c == 'W' || c == 'x' || c == 'X') && tetris_rotate(g, 1)) {
            sound_play(SFX_ID_ROTATE);
        }
        if ((c == 'z' || c == 'Z') && tetris_rotate(g, -1)) {
            sound_play(SFX_ID_ROTATE);
        }
        if (c == 's' || c == 'S') {
            if (tetris_move(g, 0, 1)) {
                g->score += 1;
                g->dirty_hud = true;
            }
        }
        if (c == ' ') {
            tetris_hard_drop(g);
            sound_play(SFX_ID_DROP);
        }
        if (c == 'c' || c == 'C' || c == 'h' || c == 'H') {
            tetris_hold(g);
            sound_play(SFX_ID_HOLD);
        }
    }
}

void kmain(void) {
    mouse_t mouse;
    bool has_mouse = mouse_init(&mouse, GFX_W, GFX_H);

    uint16_t saved_w = 0, saved_tc = 0;
    gfx_init_320x240_4bpp(&saved_w, &saved_tc);
    xv_prep();
    copper_init();
    sound_init();

    uint32_t seed = 0x20261219UL;
    tetris_t game;
    tetris_init(&game, seed);

    draw_static_chrome();
    gfx_save_background();
    render_hud(&game);
    render_board(&game);
    gfx_present();

    int prev_mx = mouse.x;
    int prev_my = mouse.y;
    if (has_mouse) {
        draw_cursor(mouse.x, mouse.y);
        gfx_present_rect(mouse.x, mouse.y, 8, 8);
    }

    bool quit = false;
    while (!quit) {
        seed++;
        handle_keyboard(&game, &quit, &seed);
        if (quit) break;

        bool cursor_moved = false;
        if (has_mouse) {
            mouse_update(&mouse);
            cursor_moved = (mouse.x != prev_mx) || (mouse.y != prev_my);

            /* Horizontal mouse tracking over playfield */
            if (cursor_moved && !game.paused && !game.game_over && mouse.x >= WELL_X && mouse.x < WELL_X + WELL_W) {
                int8_t col = (int8_t)((mouse.x - WELL_X) / CELL_SZ) - 1;
                if (tetris_move_to_col(&game, col)) {
                    sound_play(SFX_ID_MOVE);
                }
            }

            if (mouse_pressed(&mouse, MOUSE_BTN_RIGHT)) {
                if (tetris_rotate(&game, 1)) {
                    sound_play(SFX_ID_ROTATE);
                }
            }

            if (mouse_pressed(&mouse, MOUSE_BTN_LEFT)) {
                if (point_in_rect(mouse.x, mouse.y, BTN_X, BTN_HOLD_Y, BTN_W, BTN_H)) {
                    tetris_hold(&game);
                    sound_play(SFX_ID_HOLD);
                } else if (point_in_rect(mouse.x, mouse.y, BTN_X, BTN_PAUSE_Y, BTN_W, BTN_H)) {
                    game.paused = !game.paused;
                    game.dirty_board = true;
                } else if (point_in_rect(mouse.x, mouse.y, BTN_X, BTN_NEW_Y, BTN_W, BTN_H)) {
                    tetris_init(&game, seed);
                } else if (point_in_rect(mouse.x, mouse.y, BTN_X, BTN_QUIT_Y, BTN_W, BTN_H)) {
                    quit = true;
                } else if (point_in_rect(mouse.x, mouse.y, WELL_X, WELL_Y, WELL_W, WELL_H)) {
                    tetris_hard_drop(&game);
                    sound_play(SFX_ID_DROP);
                }
            }
        }

        static uint16_t prev_lines = 0;
        static bool prev_over = false;

        tetris_tick(&game);

        if (game.lines > prev_lines) {
            uint16_t diff = game.lines - prev_lines;
            sound_play((diff >= 4) ? SFX_ID_TETRIS : SFX_ID_CLEAR);
        }
        if (game.game_over && !prev_over) {
            sound_play(SFX_ID_GAMEOVER);
        }
        prev_lines = game.lines;
        prev_over = game.game_over;

        sound_tick(game.paused, game.game_over);

        static bool was_flashing = false;
        bool flashing = (game.clear_flash_timer > 0);

        if (game.dirty_hud || flashing || was_flashing) {
            copper_update(game.level, game.last_clear_row, game.clear_flash_timer);
            was_flashing = flashing;
        }

        if (game.dirty_hud || game.dirty_board || cursor_moved) {
            int min_x = GFX_W, min_y = GFX_H, max_x = 0, max_y = 0;

            if (has_mouse) {
                gfx_restore_rect(prev_mx, prev_my, 8, 8);
                if (cursor_moved) {
                    min_x = (prev_mx < mouse.x) ? prev_mx : mouse.x;
                    min_y = (prev_my < mouse.y) ? prev_my : mouse.y;
                    max_x = ((prev_mx > mouse.x) ? prev_mx : mouse.x) + 8;
                    max_y = ((prev_my > mouse.y) ? prev_my : mouse.y) + 8;
                }
            }
            if (game.dirty_hud) {
                render_hud(&game);
                if (HOLD_X - 1 < min_x) min_x = HOLD_X - 1;
                if (HOLD_Y - 1 < min_y) min_y = HOLD_Y - 1;
                if (300 > max_x) max_x = 300;
                if (146 > max_y) max_y = 146;
                game.dirty_hud = false;
            }
            if (game.dirty_board) {
                render_board(&game);
                if (WELL_X < min_x) min_x = WELL_X;
                if (WELL_Y < min_y) min_y = WELL_Y;
                if (WELL_X + WELL_W > max_x) max_x = WELL_X + WELL_W;
                if (WELL_Y + WELL_H > max_y) max_y = WELL_Y + WELL_H;
                game.dirty_board = false;
            }
            if (has_mouse) {
                draw_cursor(mouse.x, mouse.y);
            }
            if (max_x > min_x && max_y > min_y) {
                gfx_present_rect(min_x, min_y, max_x - min_x, max_y - min_y);
            }

            prev_mx = mouse.x;
            prev_my = mouse.y;
        } else {
            xwait_not_vblank();
            xwait_vblank();
        }
    }

    sound_shutdown();
    copper_shutdown();
    gfx_restore_console(saved_w, saved_tc);
}

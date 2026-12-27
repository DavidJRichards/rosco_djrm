#ifndef XTUI_H
#define XTUI_H

#include <stdbool.h>
#include <stdint.h>

/* Shared upper-RAM staging area (safely above _bss_end ~0x0008E4CC, well below %sp ~0x004FF990) */
#define XTUI_STAGE_ADDR      0x00100000UL
#define XTUI_STAGE_MAX_BYTES 0x00080000UL /* 512 KB max staging buffer */

/* Max supported text grid (covers 640x480 80x30 up to 848x480 106x60) */
#define XTUI_MAX_COLS 106
#define XTUI_MAX_ROWS 60

/* Standard CGA/ANSI 4-bit colors (fg: 0..15, bg: 0..7) */
#define XTUI_COL_BLACK   0
#define XTUI_COL_BLUE    1
#define XTUI_COL_GREEN   2
#define XTUI_COL_CYAN    3
#define XTUI_COL_RED     4
#define XTUI_COL_MAGENTA 5
#define XTUI_COL_BROWN   6
#define XTUI_COL_SILVER  7
#define XTUI_COL_GRAY    8
#define XTUI_COL_LTBLUE  9
#define XTUI_COL_LTGREEN 10
#define XTUI_COL_LTCYAN  11
#define XTUI_COL_LTRED   12
#define XTUI_COL_YELLOW  13
#define XTUI_COL_WHITE   14

#define XTUI_ATTR(fg, bg) ((uint8_t)(((bg & 0x07U) << 4) | (fg & 0x0FU)))

/* Normalized keyboard & mouse events */
typedef enum {
    EV_NONE = 0,
    EV_KEY_CHAR,
    EV_KEY_UP,
    EV_KEY_DOWN,
    EV_KEY_LEFT,
    EV_KEY_RIGHT,
    EV_KEY_PGUP,
    EV_KEY_PGDN,
    EV_KEY_HOME,
    EV_KEY_END,
    EV_KEY_TAB,
    EV_KEY_ENTER,
    EV_KEY_ESC,
    EV_KEY_F1, EV_KEY_F2, EV_KEY_F3, EV_KEY_F4, EV_KEY_F5,
    EV_KEY_F6, EV_KEY_F7, EV_KEY_F8, EV_KEY_F9, EV_KEY_F10,
    EV_MOUSE_MOVE,
    EV_MOUSE_CLICK,
    EV_MOUSE_RCLICK
} xtui_ev_type_t;

typedef struct {
    xtui_ev_type_t type;
    char           ch;
    uint8_t        col;   /* Mouse column (0..cols-1) */
    uint8_t        row;   /* Mouse row    (0..rows-1) */
    uint8_t        btns;  /* Bit 1 = Left, Bit 0 = Right */
} xtui_event_t;

/* Virtual Scrollable List Widget */
typedef void (*xtui_row_cb_t)(int index, char *out_buf, int max_len, uint8_t *out_attr, void *user);

typedef struct {
    uint8_t       x, y, w, h;
    const char   *title;
    int           item_count;
    int           top_index;
    int           sel_index;
    bool          focused;
    uint8_t       border_attr;
    uint8_t       focus_attr;
    uint8_t       item_attr;
    uint8_t       sel_attr;
    xtui_row_cb_t get_row;
    void         *user;
} xtui_list_t;

/* Lifecycle & Screen Dimensions */
void xtui_init(void);
void xtui_shutdown(void);
uint8_t xtui_cols(void);
uint8_t xtui_rows(void);

/* Drawing Primitives (into shadow buffer) */
void xtui_clear(uint8_t attr);
void xtui_putc(int x, int y, char ch, uint8_t attr);
void xtui_puts(int x, int y, const char *s, uint8_t attr);
void xtui_puts_clipped(int x, int y, int max_w, const char *s, uint8_t attr);
void xtui_fill_rect(int x, int y, int w, int h, char ch, uint8_t attr);
void xtui_draw_box(int x, int y, int w, int h, bool double_line, const char *title, uint8_t attr);
void xtui_draw_hline(int x, int y, int w, bool double_line, uint8_t attr);

/* Widgets & Popups */
void xtui_list_draw(xtui_list_t *lst);
bool xtui_list_handle_event(xtui_list_t *lst, const xtui_event_t *ev, bool *activated);
void xtui_message_box(const char *title, const char *line1, const char *line2);
bool xtui_confirm_box(const char *title, const char *line1, const char *line2);
bool xtui_input_box(const char *title, const char *prompt, char *buf, int max_len);

/* Dirty-Span Flush & Input Polling */
void xtui_refresh(void);
bool xtui_poll_event(xtui_event_t *ev);


#endif

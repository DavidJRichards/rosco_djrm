#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <machine.h>
#include "xclock_gfx.h"

#define SYS_TICK_HZ ((volatile uint32_t *)0x0000040CUL)

/* 256-entry sine table: sin(2*pi*i/256) * 256 */
static const int16_t sin256[256] = {
    0,    6,    13,   19,   25,   31,   38,   44,   50,   56,   62,   68,   74,   80,   86,   92,   98,   104,  109,
    115,  121,  126,  132,  137,  142,  147,  152,  157,  162,  167,  172,  177,  181,  185,  190,  194,  198,  202,
    206,  209,  213,  216,  220,  223,  226,  229,  231,  234,  237,  239,  241,  243,  245,  247,  248,  250,  251,
    252,  253,  254,  255,  255,  256,  256,  256,  256,  256,  255,  255,  254,  253,  252,  251,  250,  248,  247,
    245,  243,  241,  239,  237,  234,  231,  229,  226,  223,  220,  216,  213,  209,  206,  202,  198,  194,  190,
    185,  181,  177,  172,  167,  162,  157,  152,  147,  142,  137,  132,  126,  121,  115,  109,  104,  98,   92,
    86,   80,   74,   68,   62,   56,   50,   44,   38,   31,   25,   19,   13,   6,    0,    -6,   -13,  -19,  -25,
    -31,  -38,  -44,  -50,  -56,  -62,  -68,  -74,  -80,  -86,  -92,  -98,  -104, -109, -115, -121, -126, -132, -137,
    -142, -147, -152, -157, -162, -167, -172, -177, -181, -185, -190, -194, -198, -202, -206, -209, -213, -216, -220,
    -223, -226, -229, -231, -234, -237, -239, -241, -243, -245, -247, -248, -250, -251, -252, -253, -254, -255, -255,
    -256, -256, -256, -256, -256, -255, -255, -254, -253, -252, -251, -250, -248, -247, -245, -243, -241, -239, -237,
    -234, -231, -229, -226, -223, -220, -216, -213, -209, -206, -202, -198, -194, -190, -185, -181, -177, -172, -167,
    -162, -157, -152, -147, -142, -137, -132, -126, -121, -115, -109, -104, -98,  -92,  -86,  -80,  -74,  -68,  -62,
    -56,  -50,  -44,  -38,  -31,  -25,  -19,  -13,  -6};

static inline int16_t isin(uint8_t a) {
    return sin256[a];
}
static inline int16_t icos(uint8_t a) {
    return sin256[(uint8_t)(a + 64U)];
}

/* Fast integer scanline triangle filler for flat-shaded 3D faces */
static void gfx_fill_triangle(int x0, int y0, int x1, int y1, int x2, int y2, uint8_t col) {
    int tmp;
    if (y0 > y1) {
        tmp = y0;
        y0 = y1;
        y1 = tmp;
        tmp = x0;
        x0 = x1;
        x1 = tmp;
    }
    if (y1 > y2) {
        tmp = y1;
        y1 = y2;
        y2 = tmp;
        tmp = x1;
        x1 = x2;
        x2 = tmp;
    }
    if (y0 > y1) {
        tmp = y0;
        y0 = y1;
        y1 = tmp;
        tmp = x0;
        x0 = x1;
        x1 = tmp;
    }
    if (y0 == y2) return;

    int total_h = y2 - y0;
    for (int y = y0; y <= y2; y++) {
        bool second_half = (y > y1) || (y1 == y0);
        int seg_h = second_half ? (y2 - y1) : (y1 - y0);
        if (seg_h == 0) continue;

        int alpha = y - y0;
        int beta = second_half ? (y - y1) : (y - y0);
        int ax = x0 + ((x2 - x0) * alpha) / total_h;
        int bx = second_half ? (x1 + ((x2 - x1) * beta) / seg_h) : (x0 + ((x1 - x0) * beta) / seg_h);
        if (ax > bx) {
            tmp = ax;
            ax = bx;
            bx = tmp;
        }
        gfx_fill_rect(ax, y, (bx - ax) + 1, 1, col);
    }
}

typedef struct {
    int8_t x, y, z;
} vec3_t;
typedef struct {
    uint8_t a, b;
    uint8_t col;
} edge_t;
typedef struct {
    uint8_t a, b, c;
    uint8_t col;
} tri_t;

typedef struct {
    const char *name;
    uint8_t num_verts;
    uint8_t num_edges;
    uint8_t num_tris;
    const vec3_t *verts;
    const edge_t *edges;
    const tri_t *tris;
} mesh3d_t;

/* 1. Cube (8 vertices, 12 edges, 12 triangles) */
static const vec3_t cube_v[8] = {{-48, -48, -48}, {48, -48, -48}, {48, 48, -48}, {-48, 48, -48},
                                 {-48, -48, 48},  {48, -48, 48},  {48, 48, 48},  {-48, 48, 48}};
static const edge_t cube_e[12] = {{0, 1, COL_CYAN},   {1, 2, COL_CYAN},   {2, 3, COL_CYAN},   {3, 0, COL_CYAN},
                                  {4, 5, COL_YELLOW}, {5, 6, COL_YELLOW}, {6, 7, COL_YELLOW}, {7, 4, COL_YELLOW},
                                  {0, 4, COL_GREEN},  {1, 5, COL_GREEN},  {2, 6, COL_GREEN},  {3, 7, COL_GREEN}};
static const tri_t cube_t[12] = {
    {0, 1, 2, COL_BLUE},   {0, 2, 3, COL_BLUE},  /* Front (-Z) */
    {4, 6, 5, COL_CYAN},   {4, 7, 6, COL_CYAN},  /* Back (+Z) */
    {0, 5, 1, COL_GREEN},  {0, 4, 5, COL_GREEN}, /* Top (-Y) */
    {2, 7, 3, COL_TEAL},   {2, 6, 7, COL_TEAL},  /* Bottom (+Y) */
    {1, 6, 2, COL_RED},    {1, 5, 6, COL_RED},   /* Right (+X) */
    {3, 4, 0, COL_YELLOW}, {3, 7, 4, COL_YELLOW} /* Left (-X) */
};

/* 2. Square Pyramid (5 vertices, 8 edges, 6 triangles) */
static const vec3_t pyr_v[5] = {{0, -58, 0}, {-50, 44, -50}, {50, 44, -50}, {50, 44, 50}, {-50, 44, 50}};
static const edge_t pyr_e[8] = {{0, 1, COL_YELLOW}, {0, 2, COL_YELLOW}, {0, 3, COL_YELLOW}, {0, 4, COL_YELLOW},
                                {1, 2, COL_CYAN},   {2, 3, COL_CYAN},   {3, 4, COL_CYAN},   {4, 1, COL_CYAN}};
static const tri_t pyr_t[6] = {{0, 2, 1, COL_RED},    {0, 3, 2, COL_GREEN}, {0, 4, 3, COL_CYAN},
                               {0, 1, 4, COL_YELLOW}, {1, 2, 3, COL_BLUE},  {1, 3, 4, COL_BLUE}};

/* 3. Octahedron (6 vertices, 12 edges, 8 triangles) */
static const vec3_t oct_v[6] = {{0, -64, 0}, {0, 64, 0}, {-64, 0, 0}, {64, 0, 0}, {0, 0, -64}, {0, 0, 64}};
static const edge_t oct_e[12] = {{0, 2, COL_CYAN},   {0, 3, COL_CYAN},   {0, 4, COL_CYAN},   {0, 5, COL_CYAN},
                                 {1, 2, COL_YELLOW}, {1, 3, COL_YELLOW}, {1, 4, COL_YELLOW}, {1, 5, COL_YELLOW},
                                 {2, 4, COL_GREEN},  {4, 3, COL_GREEN},  {3, 5, COL_GREEN},  {5, 2, COL_GREEN}};
static const tri_t oct_t[8] = {{0, 4, 2, COL_CYAN},   {0, 3, 4, COL_BLUE}, {0, 5, 3, COL_GREEN},  {0, 2, 5, COL_TEAL},
                               {1, 2, 4, COL_YELLOW}, {1, 4, 3, COL_RED},  {1, 3, 5, COL_SILVER}, {1, 5, 2, COL_WHITE}};

/* 4. Icosahedron (12 vertices, 30 edges, 20 triangles) */
static const vec3_t ico_v[12] = {{-36, -58, 0}, {36, -58, 0}, {-36, 58, 0},  {36, 58, 0},  {0, -36, -58}, {0, 36, -58},
                                 {0, -36, 58},  {0, 36, 58},  {-58, 0, -36}, {-58, 0, 36}, {58, 0, -36},  {58, 0, 36}};
static const edge_t ico_e[30] = {
    {0, 1, COL_YELLOW}, {0, 4, COL_CYAN},   {0, 6, COL_CYAN},   {0, 8, COL_GREEN},  {0, 9, COL_GREEN},
    {1, 4, COL_CYAN},   {1, 6, COL_CYAN},   {1, 10, COL_GREEN}, {1, 11, COL_GREEN}, {2, 3, COL_YELLOW},
    {2, 5, COL_CYAN},   {2, 7, COL_CYAN},   {2, 8, COL_GREEN},  {2, 9, COL_GREEN},  {3, 5, COL_CYAN},
    {3, 7, COL_CYAN},   {3, 10, COL_GREEN}, {3, 11, COL_GREEN}, {4, 5, COL_YELLOW}, {4, 8, COL_WHITE},
    {4, 10, COL_WHITE}, {6, 7, COL_YELLOW}, {6, 9, COL_WHITE},  {6, 11, COL_WHITE}, {8, 9, COL_RED},
    {10, 11, COL_RED},  {5, 8, COL_TEAL},   {5, 10, COL_TEAL},  {7, 9, COL_TEAL},   {7, 11, COL_TEAL}};
/* True 20 convex equilateral faces of the regular icosahedron (outward +Z winding) */
static const tri_t ico_t[20] = {
    {0, 6, 1, COL_RED},     {0, 1, 4, COL_YELLOW}, {0, 4, 8, COL_GREEN}, {0, 8, 9, COL_CYAN},   {0, 9, 6, COL_BLUE},
    {1, 6, 11, COL_GREEN},  {6, 9, 7, COL_YELLOW}, {9, 8, 2, COL_RED},   {8, 4, 5, COL_SILVER}, {4, 1, 10, COL_TEAL},
    {1, 11, 10, COL_WHITE}, {6, 7, 11, COL_TEAL},  {9, 2, 7, COL_OLIVE}, {8, 5, 2, COL_YELLOW}, {4, 10, 5, COL_RED},
    {3, 11, 7, COL_BLUE},   {3, 7, 2, COL_GREEN},  {3, 2, 5, COL_CYAN},  {3, 5, 10, COL_OLIVE}, {3, 10, 11, COL_RED}};

static const mesh3d_t meshes[4] = {{"CUBE", 8, 12, 12, cube_v, cube_e, cube_t},
                                   {"PYRAMID", 5, 8, 6, pyr_v, pyr_e, pyr_t},
                                   {"OCTAHEDRON", 6, 12, 8, oct_v, oct_e, oct_t},
                                   {"ICOSAHEDRON", 12, 30, 20, ico_v, ico_e, ico_t}};
// cut
static void draw_static_frame(void) {
    gfx_clear(COL_NAVY);
    gfx_fill_rect(10, 8, 300, 224, COL_BLACK);
    gfx_draw_rect(10, 8, 300, 224, COL_CYAN);
    gfx_draw_rect(12, 10, 296, 220, COL_TEAL);

    gfx_draw_str_5x7(20, 16, "ROSCO M68K 3D", COL_YELLOW, 0xFF, 1);
    gfx_draw_str_5x7(16, 218, "[S] SHAPE  [M] MODE  [SPACE] PAUSE  [Q] QUIT", COL_SILVER, 0xFF, 1);
}

void kmain(void) {
    uint16_t saved_w = 0, saved_tc = 0;
    gfx_init_320x240_4bpp(&saved_w, &saved_tc);

    draw_static_frame();
    gfx_save_background();
    gfx_present();

    uint8_t shape_idx = 0; /* 0=Cube, 1=Pyramid, 2=Octahedron, 3=Icosahedron */
    uint8_t render_md = 0; /* 0=Wireframe, 1=Ball & Stick, 2=Flat Shaded */
    bool paused = false;

    uint8_t ax = 16, ay = 0, az = 8;
    int8_t dx = 2, dy = 3, dz = 1;

    int16_t sx[16], sy[16], sz[16];
    uint32_t fps_t0 = *SYS_TICK_HZ;
    uint16_t frames = 0;
    uint16_t fps = 0;
    /* Update inside kmain() in software/x3d/main.c */
    int prev_x0 = 90, prev_y0 = 50, prev_x1 = 230, prev_y1 = 195;

    while (true) {
        while (mcCheckchar()) {
            char ch = (char)mcReadchar();
            if (ch == 'q' || ch == 'Q' || ch == 27) {
                gfx_restore_console(saved_w, saved_tc);
                return;
            } else if (ch == 's' || ch == 'S') {
                shape_idx = (uint8_t)((shape_idx + 1) % 4);
            } else if (ch == 'm' || ch == 'M') {
                render_md = (uint8_t)((render_md + 1) % 3);
            } else if (ch == ' ') {
                paused = !paused;
            } else if (ch == 'r' || ch == 'R') {
                ax = 0;
                ay = 0;
                az = 0;
            }
        }

        const mesh3d_t *m = &meshes[shape_idx];
        int16_t sxa = isin(ax), cxa = icos(ax);
        int16_t sya = isin(ay), cya = icos(ay);
        int16_t sza = isin(az), cza = icos(az);

        int cur_x0 = 319, cur_y0 = 239, cur_x1 = 0, cur_y1 = 0;

        for (uint8_t i = 0; i < m->num_verts; i++) {
            int32_t x = m->verts[i].x;
            int32_t y = m->verts[i].y;
            int32_t z = m->verts[i].z;

            int32_t y1 = (y * cxa - z * sxa) >> 8;
            int32_t z1 = (y * sxa + z * cxa) >> 8;
            int32_t x2 = (x * cya + z1 * sya) >> 8;
            int32_t z2 = (-x * sya + z1 * cya) >> 8;
            int32_t x3 = (x2 * cza - y1 * sza) >> 8;
            int32_t y3 = (x2 * sza + y1 * cza) >> 8;

            int32_t denom = 230 - z2;
            if (denom < 60) denom = 60;
            sx[i] = (int16_t)(160 + (x3 * 220) / denom);
            sy[i] = (int16_t)(122 + (y3 * 220) / denom);
            sz[i] = (int16_t)z2;

            if (sx[i] < cur_x0) cur_x0 = sx[i];
            if (sx[i] > cur_x1) cur_x1 = sx[i];
            if (sy[i] < cur_y0) cur_y0 = sy[i];
            if (sy[i] > cur_y1) cur_y1 = sy[i];
        }

        /* Pad 4px for vertex spheres / line thickness and union with previous frame */
        cur_x0 -= 4;
        cur_y0 -= 4;
        cur_x1 += 4;
        cur_y1 += 4;
        int dx0 = (cur_x0 < prev_x0) ? cur_x0 : prev_x0;
        int dy0 = (cur_y0 < prev_y0) ? cur_y0 : prev_y0;
        int dx1 = (cur_x1 > prev_x1) ? cur_x1 : prev_x1;
        int dy1 = (cur_y1 > prev_y1) ? cur_y1 : prev_y1;

        if (dx0 < 16) dx0 = 16;
        if (dy0 < 26) dy0 = 26;
        if (dx1 > 303) dx1 = 303;
        if (dy1 > 213) dy1 = 213;

        prev_x0 = cur_x0;
        prev_y0 = cur_y0;
        prev_x1 = cur_x1;
        prev_y1 = cur_y1;

        /* Restore only the tight dirty box around the shape */
        gfx_restore_rect(dx0, dy0, (dx1 - dx0) + 1, (dy1 - dy0) + 1);

        if (render_md == 2) {
            /* Flat-shaded faces with 2D cross-product back-face culling (screen +Y is down) */
            for (uint8_t i = 0; i < m->num_tris; i++) {
                uint8_t a = m->tris[i].a, b = m->tris[i].b, c = m->tris[i].c;
                int32_t cross = (int32_t)(sx[b] - sx[a]) * (sy[c] - sy[a]) - (int32_t)(sy[b] - sy[a]) * (sx[c] - sx[a]);
                if (cross < 0) {
                    gfx_fill_triangle(sx[a], sy[a], sx[b], sy[b], sx[c], sy[c], m->tris[i].col);
                }
            }
        } else {
            for (uint8_t i = 0; i < m->num_edges; i++) {
                uint8_t a = m->edges[i].a, b = m->edges[i].b;
                gfx_line(sx[a], sy[a], sx[b], sy[b], m->edges[i].col);
            }
            if (render_md == 1) {
                for (uint8_t i = 0; i < m->num_verts; i++) {
                    if (sz[i] <= 0) gfx_fill_circle(sx[i], sy[i], 3, COL_GRAY);
                }
                for (uint8_t i = 0; i < m->num_verts; i++) {
                    if (sz[i] > 0) gfx_fill_circle(sx[i], sy[i], 3, COL_WHITE);
                }
            }
        }

        /* Blit ONLY the tight bounding box to Xosera VRAM */
        gfx_present_rect(dx0, dy0, (dx1 - dx0) + 1, (dy1 - dy0) + 1);

        if (!paused) {
            ax = (uint8_t)(ax + dx);
            ay = (uint8_t)(ay + dy);
            az = (uint8_t)(az + dz);
        }

        frames++;
        uint32_t now_t = *SYS_TICK_HZ;
        if ((uint32_t)(now_t - fps_t0) >= 200UL) {
            fps = frames;
            frames = 0;
            fps_t0 = now_t;

            /* Update HUD text only once per second (190x8 px) instead of every frame! */
            const char *md_name = (render_md == 0) ? "WIREFRAME" : (render_md == 1) ? "VERTICES" : "SOLID";
            char hud[48];
            snprintf(hud, sizeof(hud), "%-11s  %-9s  FPS:%u", m->name, md_name, (unsigned)fps);
            gfx_restore_rect(110, 16, 190, 8);
            gfx_draw_str_5x7(110, 16, hud, COL_GREEN, 0xFF, 1);
            gfx_present_rect(110, 16, 190, 8);
        }
    }
}

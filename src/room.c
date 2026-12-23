#include "ck.h"

#include <math.h>
#include <string.h>

/* The room the cat has in your terminal: a floor, a window with the sky you
 * have outside, a sill, a cushion, a bowl, and a mug that will not stay on
 * the sill. */

static ck_px px(int r, int g, int b) { ck_px p = {(uint8_t)r, (uint8_t)g, (uint8_t)b, 255}; return p; }

static void dot(ck_room* r, int x, int y, ck_px c) {
    if (x >= 0 && y >= 0 && x < r->cols * 2 && y < r->rows * 4) r->px[y * CK_COLS * 2 + x] = c;
}

static void bar(ck_room* r, int x0, int y0, int x1, int y1, ck_px c) {
    for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) dot(r, x, y, c);
}

void ck_room_layout(ck_room* r, int cols, int rows) {
    r->cols = cols < 1 ? 1 : cols > CK_COLS ? CK_COLS : cols;
    r->rows = rows < 1 ? 1 : rows > CK_ROWS ? CK_ROWS : rows;
    float w = (float)(r->cols * 2), h = (float)(r->rows * 4);
    r->floor = h - 10.0f;
    ck_world* o = &r->world;
    memset(o, 0, sizeof(*o));
    o->x1 = w;
    o->y1 = h;
    o->ledge[0] = (ck_ledge){1.0f, w - 1.0f, r->floor, CK_HOME | CK_BOWL | CK_COZY};
    o->ledges = 1;
    r->window_w = 0;
    if (rows >= 22 && cols >= 56) {
        r->window_w = 78;
        r->window_h = r->rows >= 26 ? 48 : 40;
        r->window_x = (int)(w * 0.60f) - 39;
        if (r->window_x + r->window_w > (int)w - 8) r->window_x = (int)w - 8 - r->window_w;
        r->window_y = (int)r->floor - 34 - r->window_h;
        o->ledge[0].flags = CK_HOME | CK_BOWL;
        o->ledge[1] = (ck_ledge){(float)r->window_x - 5.0f, (float)(r->window_x + r->window_w) + 5.0f, r->floor - 33.0f, CK_VIEW};
        o->ledge[2] = (ck_ledge){6.0f, 46.0f, r->floor - 3.0f, CK_COZY};
        o->ledges = 3;
        o->things = 1;
        o->thing[0] = (ck_thing){o->ledge[1].x1 - 6.0f, o->ledge[1].y, 1, 1};
    }
    r->thing_away = 0.0f;
    if (r->moth.rng.s == 0) ck_moth_init(&r->moth, w * 0.7f, h * 0.35f, 7);
}

void ck_room_step(ck_room* r, ck_cat* cat, float dt, float hour) {
    ck_world* o = &r->world;
    float hx = r->window_w ? (float)(r->window_x + r->window_w / 2) : (float)r->cols;
    float hy = r->window_w ? (float)(r->window_y + r->window_h / 2) : (float)r->rows * 1.6f;
    if (o->moth) {
        ck_moth_step(&r->moth, dt, hx, hy, 46.0f);
        if (r->moth.y > r->floor - 4.0f) r->moth.y = r->floor - 4.0f;
        if (r->moth.y < 3.0f) r->moth.y = 3.0f;
        o->moth_x = r->moth.x;
        o->moth_y = r->moth.y;
    }
    ck_cat_step(cat, o, dt, hour);
    if (cat->event == CK_EV_PUSHED && o->things) {
        o->thing[0].there = 0;
        r->thing_x = o->thing[0].x;
        r->thing_y = o->thing[0].y;
        r->thing_vx = 22.0f;
        r->thing_vy = 0.0f;
        r->thing_away = 0.001f;
    }
    cat->event = CK_EV_NONE;
    if (r->thing_away > 0.0f) {
        r->thing_away += dt;
        if (r->thing_y < r->floor) {
            r->thing_vy += 430.0f * dt;
            r->thing_x += r->thing_vx * dt;
            r->thing_y += r->thing_vy * dt;
            if (r->thing_y > r->floor) r->thing_y = r->floor;
        }
        if (r->thing_away > 90.0f && o->things) { r->thing_away = 0.0f; o->thing[0].there = 1; }
    }
}

static ck_px sky(float hour, float height) {
    /* Colours at the top and bottom of the pane through the day. */
    static const float key[8][7] = {
        {0.0f, 16, 20, 46, 28, 34, 72}, {5.0f, 22, 28, 62, 66, 58, 104}, {6.6f, 74, 98, 158, 244, 166, 126},
        {8.5f, 112, 168, 220, 196, 220, 232}, {16.5f, 104, 160, 214, 200, 218, 226}, {18.6f, 72, 70, 132, 242, 134, 92},
        {20.2f, 24, 28, 66, 82, 60, 108}, {24.0f, 16, 20, 46, 28, 34, 72}};
    int i = 0;
    while (i < 6 && hour >= key[i + 1][0]) i++;
    float t = (hour - key[i][0]) / (key[i + 1][0] - key[i][0]);
    float c[3];
    for (int k = 0; k < 3; k++) {
        float a = key[i][1 + k] + (key[i + 1][1 + k] - key[i][1 + k]) * t;
        float b = key[i][4 + k] + (key[i + 1][4 + k] - key[i][4 + k]) * t;
        c[k] = a + (b - a) * height;
    }
    return px((int)c[0], (int)c[1], (int)c[2]);
}

static void draw_window(ck_room* r, float hour, float moon) {
    int x0 = r->window_x, y0 = r->window_y, w = r->window_w, h = r->window_h;
    ck_px wood = px(150, 96, 62), shade = px(104, 64, 48), top = px(196, 136, 88);
    int dark = hour < 5.6f || hour > 19.6f;
    for (int y = 0; y < h; y++) {
        ck_px c = sky(hour, floorf((float)y / 6.0f) * 6.0f / (float)h);
        bar(r, x0, y0 + y, x0 + w, y0 + y + 1, c);
    }
    if (dark) {
        for (uint32_t i = 0; i < 16; i++) {
            uint64_t k = ck_mix(i * 77U + 5U);
            int sx = x0 + 3 + (int)(k % (uint64_t)(w - 6)), sy = y0 + 2 + (int)((k >> 20) % (uint64_t)(h * 2 / 3));
            dot(r, sx, sy, (k >> 40) & 1 ? px(150, 156, 200) : px(220, 220, 235));
        }
        /* The real phase: moon runs 0 new, 0.5 full, 1 new. */
        float cx = (float)(x0 + w) - 17.0f, cy = (float)y0 + 11.0f, rad = 6.2f;
        float term = cosf(moon * 6.2831853f);
        for (int y = -7; y <= 7; y++)
            for (int x = -7; x <= 7; x++) {
                float fx = (float)x, fy = (float)y;
                if (fx * fx + fy * fy > rad * rad) continue;
                float edge = term * sqrtf(rad * rad - fy * fy);
                int lit = moon < 0.5f ? fx > edge : fx < -edge;
                dot(r, (int)cx + x, (int)cy + y, lit ? px(250, 240, 208) : px(44, 48, 88));
            }
    }
    /* Roofs across the way. */
    ck_px roof = dark ? px(18, 18, 38) : px(96, 92, 112);
    for (int x = 0; x < w; x++) {
        int hill = 6 + (int)(ck_mix((uint64_t)(x / 13 + 3)) % 8U);
        bar(r, x0 + x, y0 + h - hill, x0 + x + 1, y0 + h, roof);
    }
    bar(r, x0 - 2, y0 - 3, x0 + w + 2, y0, wood);
    bar(r, x0 - 2, y0 - 3, x0 + w + 2, y0 - 2, top);
    bar(r, x0 - 3, y0 - 3, x0, y0 + h, wood);
    bar(r, x0 + w, y0 - 3, x0 + w + 3, y0 + h, shade);
    bar(r, x0 + w / 2 - 1, y0, x0 + w / 2 + 1, y0 + h, wood);
    bar(r, x0, y0 + h / 2 - 6, x0 + w, y0 + h / 2 - 4, wood);
    int sill = (int)r->world.ledge[1].y;
    bar(r, x0 - 6, sill, x0 + w + 6, sill + 2, top);
    bar(r, x0 - 6, sill + 2, x0 + w + 6, sill + 4, shade);
}

static void draw_things(ck_room* r) {
    int f = (int)r->floor;
    bar(r, 0, f, r->cols * 2, f + 1, px(120, 86, 66));
    if (!r->window_w) return;
    for (int x = 4; x < 48; x++) {
        float t = ((float)x - 26.0f) / 22.0f;
        int h = (int)(5.0f * sqrtf(1.0f - t * t));
        bar(r, x, f - h, x + 1, f - h / 2, px(196, 74, 66));
        bar(r, x, f - h / 2, x + 1, f, px(146, 48, 54));
    }
    int b = r->cols * 2 - 16;
    bar(r, b - 5, f - 5, b + 6, f - 4, px(222, 186, 130));
    bar(r, b - 5, f - 4, b + 6, f - 1, px(78, 134, 170));
    bar(r, b - 4, f - 1, b + 5, f, px(54, 98, 132));

    int mx = (int)r->world.thing[0].x, my = (int)r->world.thing[0].y;
    int broken = 0;
    if (r->thing_away > 0.0f) { mx = (int)r->thing_x; my = (int)r->thing_y; broken = r->thing_y >= r->floor; }
    if (broken) {
        bar(r, mx - 4, my - 2, mx - 1, my, px(232, 222, 200));
        bar(r, mx + 1, my - 3, mx + 3, my, px(232, 222, 200));
        bar(r, mx + 5, my - 1, mx + 7, my, px(200, 186, 164));
    } else {
        bar(r, mx - 3, my - 7, mx + 3, my, px(232, 222, 200));
        bar(r, mx + 1, my - 7, mx + 3, my, px(200, 186, 164));
        bar(r, mx + 3, my - 5, mx + 5, my - 4, px(200, 186, 164));
        bar(r, mx + 4, my - 4, mx + 5, my - 2, px(200, 186, 164));
        bar(r, mx - 3, my - 7, mx + 3, my - 6, px(110, 70, 52));
    }
}

void ck_room_draw(ck_room* r, const ck_cat* cat, ck_pic* pic, float hour, float moon, int ascii) {
    memset(r->px, 0, sizeof(r->px));
    if (r->window_w) draw_window(r, hour, moon);
    draw_things(r);

    ck_view v;
    ck_view_default(&v);
    v.w = CK_PIC_W; v.h = 96;
    v.ox = 80.0f; v.oy = 74.0f;
    v.heading = cat->heading;
    v.age = cat->age;
    float full = (float)r->rows * 4.0f / 29.0f;
    v.scale = 1.0f + ((full > 2.6f ? 2.6f : full < 1.2f ? 1.2f : full) - 1.0f) * cat->near;
    v.h = CK_PIC_H;
    v.oy = 74.0f + 50.0f * cat->near;
    int dark = hour < 5.6f || hour > 19.6f;
    if (dark) { v.light.key = (ck_color){1.06f, 0.95f, 0.82f}; v.light.fill = (ck_color){0.56f, 0.54f, 0.70f}; }
    ck_draw(pic, &v, &cat->coat, &cat->now);
    int ox = (int)floorf(cat->x) - 80, oy = (int)floorf(cat->y) - (int)v.oy;
    if (cat->near > 0.01f) {
        /* Up at the glass the face fills the pane, whatever its size. */
        float middle = (float)r->cols - (float)(ox + 80);
        ox += (int)(middle * cat->near);
        oy = (int)((float)oy + ((float)r->rows * 2.3f + 28.0f * v.scale - v.oy - (float)oy) * cat->near);
    }
    if (ascii) { ox &= ~1; oy &= ~3; }
    for (int y = pic->y0; y < pic->y1; y++)
        for (int x = pic->x0; x < pic->x1; x++) {
            const uint8_t* p = &pic->rgba[(y * CK_PIC_W + x) * 4];
            if (p[3]) dot(r, ox + x, oy + y, px(p[0], p[1], p[2]));
        }

    int carried = cat->carrying;
    if (r->world.moth || carried) {
        int x = carried ? ox + (int)pic->mouth_x : (int)r->moth.x, y = carried ? oy + (int)pic->mouth_y + 1 : (int)r->moth.y;
        int up = !carried && fmodf(r->moth.clock * 9.0f, 1.0f) < 0.5f;
        ck_px wing = px(238, 226, 196), body = px(150, 116, 84);
        dot(r, x, y, body); dot(r, x, y + 1, body);
        dot(r, x - 1, y + (up ? -1 : 0), wing); dot(r, x + 1, y + (up ? -1 : 0), wing);
        dot(r, x - 2, y + (up ? -1 : 1), wing); dot(r, x + 2, y + (up ? -1 : 1), wing);
    }

    for (int row = 0; row < r->rows; row++)
        for (int col = 0; col < r->cols; col++) {
            ck_px b[8];
            for (int i = 0; i < 8; i++) b[i] = r->px[(row * 4 + i / 2) * CK_COLS * 2 + col * 2 + i % 2];
            ck_cell* c = &r->cell[row * CK_COLS + col];
            if (ascii) {
                uint32_t face = ck_ascii_face(pic, (col * 2 - ox) & ~1, (row * 4 - oy) & ~3);
                ck_cell_ascii(b, c);
                if (face) c->glyph = face;
            } else ck_cell_blocks(b, c);
        }
}

void ck_room_text(ck_room* r, int col, int row, const char* s, ck_px ink) {
    if (row < 0 || row >= r->rows) return;
    while (*s && col < r->cols) {
        /* Names may be UTF-8; decode leniently and give each code point one cell. */
        unsigned char b = (unsigned char)*s++;
        uint32_t cp = b;
        int more = b >= 0xf0 ? 3 : b >= 0xe0 ? 2 : b >= 0xc0 ? 1 : 0;
        if (more) cp = b & (0x3fU >> more);
        while (more-- > 0 && ((unsigned char)*s & 0xc0) == 0x80) cp = cp << 6 | ((unsigned char)*s++ & 0x3fU);
        if (cp < 32 || cp == 127) cp = '?';
        if (col >= 0) {
            ck_cell* c = &r->cell[row * CK_COLS + col];
            memset(c, 0, sizeof(*c));
            c->glyph = cp;
            c->ink = ink;
        }
        col++;
    }
}

#include "ck.h"

#include <math.h>
#include <string.h>

/* Turns pixels into characters. Each cell gets the block glyph and the two
 * colours that lose the least. */

static const uint32_t quadrant[16] = {
    ' ', 0x2598, 0x259d, 0x2580, 0x2596, 0x258c, 0x259e, 0x259b,
    0x2597, 0x259a, 0x2590, 0x259c, 0x2584, 0x2599, 0x259f, 0x2588};

typedef struct { float r, g, b, n; } Mean;

static void take(Mean* m, ck_px p) { m->r += p.r; m->g += p.g; m->b += p.b; m->n += 1.0f; }

static ck_px settle(Mean m) {
    ck_px p = {0, 0, 0, 0};
    if (m.n <= 0.0f) return p;
    p.r = (uint8_t)(m.r / m.n + 0.5f); p.g = (uint8_t)(m.g / m.n + 0.5f); p.b = (uint8_t)(m.b / m.n + 0.5f);
    p.a = 255;
    return p;
}

static float apart(ck_px a, ck_px b) {
    float r = (float)a.r - (float)b.r, g = (float)a.g - (float)b.g, l = (float)a.b - (float)b.b;
    return 0.30f * r * r + 0.59f * g * g + 0.11f * l * l;
}

void ck_cell_blocks(const ck_px block[8], ck_cell* out) {
    /* Quarter q covers pixels (q & 1, 2 * (q >> 1)) and the one below. */
    ck_px quarter[4];
    int solid = 0;
    memset(out, 0, sizeof(*out));
    out->glyph = ' ';
    for (int q = 0; q < 4; q++) {
        ck_px a = block[(q >> 1) * 4 + (q & 1)], b = block[(q >> 1) * 4 + 2 + (q & 1)];
        Mean m = {0};
        if (a.a) take(&m, a);
        if (b.a) take(&m, b);
        quarter[q] = settle(m);
        if (m.n > 0.0f) solid |= 1 << q;
    }
    if (!solid) return;
    if (solid != 15) {
        Mean ink = {0};
        for (int q = 0; q < 4; q++) if (solid >> q & 1) take(&ink, quarter[q]);
        out->glyph = quadrant[solid];
        out->ink = settle(ink);
        return;
    }
    float best = 1e12f;
    for (int mask = 8; mask < 16; mask++) {
        Mean ink = {0}, paper = {0};
        for (int q = 0; q < 4; q++) take(mask >> q & 1 ? &ink : &paper, quarter[q]);
        ck_px i = settle(ink), p = settle(paper);
        float loss = 0.0f;
        for (int q = 0; q < 4; q++) loss += apart(quarter[q], mask >> q & 1 ? i : p);
        if (mask == 15) loss -= 0.01f;
        if (loss < best) {
            best = loss;
            out->glyph = quadrant[mask];
            out->ink = i;
            out->paper = p;
        }
    }
}

/* Without colour the outline has to do the work: match the covered corner of
 * the cell to a character with ink in the same place, and shade the inside. */
void ck_cell_ascii(const ck_px block[8], ck_cell* out) {
    int cover = 0, n = 0;
    float light = 0.0f;
    memset(out, 0, sizeof(*out));
    out->glyph = ' ';
    for (int i = 0; i < 8; i++) {
        if (!block[i].a) continue;
        cover |= 1 << i;
        n++;
        light += 0.30f * block[i].r + 0.59f * block[i].g + 0.11f * block[i].b;
    }
    if (!n) return;
    light /= (float)n;
    int left = cover & 0x55, right = cover & 0xaa, top = cover & 0x0f, low = cover & 0xf0;
    if (n >= 7) {
        static const char ramp[] = "@@##*=::.";
        int at = (int)(light / 256.0f * 9.0f);
        out->glyph = (uint32_t)ramp[at > 8 ? 8 : at];
    } else if (!right) out->glyph = low ? '|' : '\'';
    else if (!left) out->glyph = low ? '|' : '\'';
    else if (!low) out->glyph = n > 2 ? '"' : '\'';
    else if (!top) out->glyph = n > 2 ? '_' : '.';
    else {
        int l = (cover & 1) + (cover >> 2 & 1) + (cover >> 4 & 1) + (cover >> 6 & 1);
        int lt = (cover & 1) + (cover >> 2 & 1), rt = (cover >> 1 & 1) + (cover >> 3 & 1);
        out->glyph = l == n - l ? (lt > rt ? '/' : '\\') : l > n - l ? '\\' : '/';
    }
}

uint32_t ck_ascii_face(const ck_pic* pic, int x, int y) {
    int col = x >> 1, row = y >> 2;
    for (int i = 0; i < 2; i++)
        if ((pic->eyes >> i & 1) && (int)pic->eye_x[i] >> 1 == col && (int)pic->eye_y[i] >> 2 == row) return pic->lid < 0.4f ? '-' : 'o';
    if ((pic->eyes & 4) && (int)pic->mouth_x >> 1 == col && ((int)pic->mouth_y - 2) >> 2 == row) return '^';
    return 0;
}

size_t ck_utf8(uint32_t cp, char out[4]) {
    if (cp < 0x80U) { out[0] = (char)cp; return 1; }
    if (cp < 0x800U) { out[0] = (char)(0xc0U | cp >> 6); out[1] = (char)(0x80U | (cp & 63U)); return 2; }
    if (cp < 0x10000U) {
        out[0] = (char)(0xe0U | cp >> 12); out[1] = (char)(0x80U | (cp >> 6 & 63U)); out[2] = (char)(0x80U | (cp & 63U));
        return 3;
    }
    out[0] = (char)(0xf0U | (cp >> 18 & 7U)); out[1] = (char)(0x80U | (cp >> 12 & 63U));
    out[2] = (char)(0x80U | (cp >> 6 & 63U)); out[3] = (char)(0x80U | (cp & 63U));
    return 4;
}

int ck_color_256(ck_px c) {
    static const uint8_t steps[6] = {0, 95, 135, 175, 215, 255};
    int at[3];
    uint8_t v[3] = {c.r, c.g, c.b};
    for (int i = 0; i < 3; i++) {
        int best = 0;
        for (int j = 1; j < 6; j++) {
            int a = v[i] - steps[j], b = v[i] - steps[best];
            if (a * a < b * b) best = j;
        }
        at[i] = best;
    }
    ck_px cube = {steps[at[0]], steps[at[1]], steps[at[2]], 255};
    int grey = ((int)c.r + c.g + c.b) / 3;
    int g = grey < 8 ? 0 : grey > 238 ? 23 : (grey - 3) / 10;
    uint8_t level = (uint8_t)(8 + 10 * g);
    ck_px ramp = {level, level, level, 255};
    return apart(c, ramp) < apart(c, cube) ? 232 + g : 16 + 36 * at[0] + 6 * at[1] + at[2];
}

/* ---------- the prompt cat ---------- */

typedef struct { char* p; size_t cap, len; } Text;

static void add(Text* t, const char* s) {
    while (*s && t->len + 1 < t->cap) t->p[t->len++] = *s++;
    if (t->cap) t->p[t->len] = '\0';
}

static void add_int(Text* t, int n) {
    char b[8];
    int at = 7;
    b[at] = '\0';
    do { b[--at] = (char)('0' + n % 10); n /= 10; } while (n && at > 0);
    add(t, &b[at]);
}

static uint8_t lift(float x) {
    /* Black fur still has to show on a black prompt. */
    float v = 0.30f + 0.70f * x;
    return (uint8_t)(v >= 1.0f ? 255.0f : v * 255.0f);
}

static void ink(Text* t, ck_color_mode mode, ck_color c, const char* open, const char* close) {
    if (mode == CK_COLOR_NONE) return;
    ck_px p = {lift(c.r), lift(c.g), lift(c.b), 255};
    add(t, open);
    if (mode == CK_COLOR_TRUE) {
        add(t, "\x1b[38;2;"); add_int(t, p.r); add(t, ";"); add_int(t, p.g); add(t, ";"); add_int(t, p.b);
    } else {
        add(t, "\x1b[38;5;"); add_int(t, ck_color_256(p));
    }
    add(t, "m");
    add(t, close);
}

int ck_line(const ck_state* s, ck_color_mode mode, const char* open, const char* close, char* out, size_t cap) {
    Text t = {out, cap, 0};
    if (cap) out[0] = '\0';
    ck_coat c;
    ck_coat_from_genome(s->genome, &c);
    const ck_mind* m = &s->mind;
    const char* eye = "o";
    const char* tail = "  ";
    switch (m->act) {
        case CK_SLEEP: eye = "-"; tail = " z"; break;
        case CK_LOAF: case CK_KNEAD: eye = "-"; tail = "  "; break;
        case CK_GROOM: eye = "u"; break;
        case CK_PLAY: eye = "O"; tail = " ,"; break;
        case CK_ZOOM: eye = "O"; tail = " ="; break;
        case CK_GIFT: eye = "^"; tail = " *"; break;
        case CK_STRETCH: eye = "~"; break;
        default: break;
    }
    if (m->tally.streak >= 3) { eye = "o"; tail = " ?"; }
    if (m->relief > 0.55f && m->act != CK_SLEEP) { eye = "^"; tail = " !"; }
    static const ck_color white = {0.95f, 0.93f, 0.90f}, pink = {0.95f, 0.55f, 0.55f}, dim = {0.45f, 0.45f, 0.50f};
    ck_color main_fur = c.white == CK_ALL_WHITE ? white : c.point ? c.body_light : c.orange == CK_ORANGE ? c.red_ground :
                        c.agouti ? c.dark_ground : c.dark;
    ck_color left = c.white == CK_ALL_WHITE ? white : c.orange ? c.red : c.dark;
    ck_color right = c.white == CK_ALL_WHITE ? white : c.orange == CK_ORANGE ? c.red : c.dark;
    ck_color cheek = c.white ? white : main_fur;
    ink(&t, mode, left, open, close); add(&t, "/\\");
    ink(&t, mode, cheek, open, close); add(&t, eye);
    ink(&t, mode, pink, open, close); add(&t, ".");
    ink(&t, mode, cheek, open, close); add(&t, eye);
    ink(&t, mode, right, open, close); add(&t, "/\\");
    ink(&t, mode, dim, open, close); add(&t, tail);
    if (mode != CK_COLOR_NONE) { add(&t, open); add(&t, "\x1b[0m"); add(&t, close); }
    return 9;
}

#include "ck.h"

#include <math.h>
#include <string.h>

#define RGB(hex) {(float)(((hex) >> 16) & 255) / 255.0f, (float)(((hex) >> 8) & 255) / 255.0f, (float)((hex) & 255) / 255.0f}

/* Eumelanin by TYRP1 then MLPH; the ground is the banded agouti hair between
 * the stripes. */
static const ck_color dark_fur[3][2] = {
    {RGB(0x2b272b), RGB(0x6d7788)}, {RGB(0x5d3b2b), RGB(0x9f8c92)}, {RGB(0x8d5534), RGB(0xc4a08b)}};
static const ck_color dark_ground[3][2] = {
    {RGB(0xa98d68), RGB(0xb9b1a8)}, {RGB(0xc2986c), RGB(0xd2c2b6)}, {RGB(0xd6a878), RGB(0xe2cbb4)}};
static const ck_color red_fur[2] = {RGB(0xcb5f22), RGB(0xdca878)};
static const ck_color red_ground[2] = {RGB(0xf0a350), RGB(0xf5dcb6)};
static const ck_color silver_ground = RGB(0xd3d5d9);
static const ck_color red_silver_ground = RGB(0xf4e4cf);
static const ck_color white_fur = RGB(0xf7f2ea);

static ck_color blend(ck_color a, ck_color b, float t) {
    ck_color c = {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t};
    return c;
}

static float clamp01(float x) { return x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x; }
static float ramp(float a, float b, float x) { return clamp01((x - a) / (b - a)); }

static int copies(const ck_genes* g, ck_locus l, int allele) {
    return (g->a[l][0] == allele) + (g->a[l][1] == allele);
}
static int sum(const ck_genes* g, ck_locus l) { return g->a[l][0] + g->a[l][1]; }

void ck_coat_from_genome(ck_genome genome, ck_coat* c) {
    ck_genes g;
    memset(c, 0, sizeof(*c));
    if (!ck_genome_unpack(genome, &g)) {
        genome = ck_genome_from_seed(0);
        (void)ck_genome_unpack(genome, &g);
    }
    c->genome = genome;
    c->karyotype = g.karyotype;
    c->salt = (uint32_t)(ck_mix(genome) >> 32);

    /* B > b > b', so the less recessive copy wins. */
    c->pigment = g.a[CK_LOCUS_B][0] < g.a[CK_LOCUS_B][1] ? g.a[CK_LOCUS_B][0] : g.a[CK_LOCUS_B][1];
    c->dilute = copies(&g, CK_LOCUS_D, 1) == 2;
    c->agouti = copies(&g, CK_LOCUS_A, 0) > 0;

    int xs = g.karyotype == CK_XY ? 1 : 2;
    int orange = sum(&g, CK_LOCUS_O);
    c->orange = (uint8_t)(orange == 0 ? CK_NOT_ORANGE : orange == xs ? CK_ORANGE : CK_TORTIE);

    int ticked = copies(&g, CK_LOCUS_TI, 1);
    int spotted = copies(&g, CK_LOCUS_SP, 1);
    /* Ticked hides whatever pattern LVRN chose; spots only break up stripes. */
    if (ticked) c->pattern = CK_TICKED;
    else if (copies(&g, CK_LOCUS_T, 1) == 2) c->pattern = CK_BLOTCHED;
    else c->pattern = (uint8_t)(spotted == 2 ? CK_SPOTTED : CK_MACKEREL);
    c->bars = ticked == 1;
    c->broken = spotted == 1;
    c->silver = copies(&g, CK_LOCUS_I, 1) > 0;

    float reach = (float)sum(&g, CK_LOCUS_WX) / 14.0f;
    if (copies(&g, CK_LOCUS_W, 2)) { c->white = CK_ALL_WHITE; c->white_extent = 1.0f; }
    else if (copies(&g, CK_LOCUS_W, 1) == 2) { c->white = CK_HIGH_WHITE; c->white_extent = 0.55f + 0.33f * reach; }
    else if (copies(&g, CK_LOCUS_W, 1) == 1) { c->white = CK_LOW_WHITE; c->white_extent = 0.14f + 0.36f * reach; }

    if (copies(&g, CK_LOCUS_C, 0) == 0) {
        int siamese = copies(&g, CK_LOCUS_C, 2);
        c->point = (uint8_t)(siamese == 2 ? CK_POINTED : siamese == 1 ? CK_MINK : CK_SEPIA);
    }
    c->longhair = copies(&g, CK_LOCUS_L, 1) == 2;

    static const uint8_t eyes[15] = {
        CK_EYE_GREEN, CK_EYE_GREEN, CK_EYE_GREEN, CK_EYE_GREEN, CK_EYE_GREEN, CK_EYE_HAZEL, CK_EYE_HAZEL,
        CK_EYE_HAZEL, CK_EYE_GOLD, CK_EYE_GOLD, CK_EYE_GOLD, CK_EYE_GOLD, CK_EYE_COPPER, CK_EYE_COPPER, CK_EYE_COPPER};
    c->eye_left = c->eye_right = eyes[sum(&g, CK_LOCUS_EYE)];
    if (c->white == CK_ALL_WHITE) {
        int roll = g.noise & 7;
        if (roll < 4) c->eye_left = CK_EYE_BLUE;
        if (roll < 3 || roll == 4) c->eye_right = CK_EYE_BLUE;
    }
    if (c->point == CK_POINTED) c->eye_left = c->eye_right = CK_EYE_BLUE;
    if (c->point == CK_MINK) c->eye_left = c->eye_right = CK_EYE_AQUA;

    c->tortie_bias = ((float)(g.noise >> 8) / 15.0f - 0.5f) * 0.22f;
    c->size = 0.93f + 0.011f * (float)sum(&g, CK_LOCUS_SIZE) + (g.karyotype == CK_XX ? 0.0f : 0.04f);

    c->dark = dark_fur[c->pigment][c->dilute];
    c->dark_ground = c->silver ? silver_ground : dark_ground[c->pigment][c->dilute];
    c->red = red_fur[c->dilute];
    c->red_ground = c->silver ? red_silver_ground : red_ground[c->dilute];
    static const ck_color light[4] = {RGB(0xffffff), RGB(0x9a7355), RGB(0xc9ad8c), RGB(0xefe3d0)};
    c->body_light = light[c->point];
}

/* ---------- words ---------- */

typedef struct { char* p; size_t cap, len; } Text;

static void add(Text* t, const char* s) {
    while (*s && t->len + 1 < t->cap) t->p[t->len++] = *s++;
    if (t->cap) t->p[t->len] = '\0';
}

static const char* const pattern_words[] = {"", "mackerel ", "classic ", "spotted ", "ticked "};

int ck_coat_describe(const ck_coat* c, char* out, size_t cap) {
    static const char* const solid[3][2] = {{"black", "blue"}, {"chocolate", "lilac"}, {"cinnamon", "fawn"}};
    static const char* const tabby[3][2] = {{"brown", "blue"}, {"chocolate", "lilac"}, {"cinnamon", "fawn"}};
    Text t = {out, cap, 0};
    if (cap) out[0] = '\0';
    if (c->longhair) add(&t, "longhaired ");
    if (c->white == CK_ALL_WHITE) { add(&t, "white"); return (int)t.len; }

    const char* dark = solid[c->pigment][c->dilute];
    if (c->point) {
        if (c->orange == CK_ORANGE) add(&t, c->dilute ? "cream " : "red ");
        else add(&t, c->pigment == 0 && !c->dilute ? "seal " : dark), add(&t, c->pigment == 0 && !c->dilute ? "" : " ");
        if (c->orange == CK_TORTIE) add(&t, "tortie ");
        if (c->agouti && c->orange != CK_ORANGE) add(&t, "lynx ");
        add(&t, c->point == CK_POINTED ? "point" : c->point == CK_MINK ? "mink" : "sepia");
        if (c->white) add(&t, " and white");
        return (int)t.len;
    }
    int calico = c->orange == CK_TORTIE && !c->agouti && c->white_extent >= 0.34f;
    if (c->orange == CK_ORANGE) {
        /* Non-agouti cannot hide the pattern on orange hair. */
        add(&t, c->silver ? "cameo " : "");
        add(&t, c->dilute ? "cream " : "orange ");
        add(&t, pattern_words[c->pattern]);
        add(&t, "tabby");
    } else if (c->orange == CK_TORTIE) {
        if (c->dilute) add(&t, "dilute ");
        else if (c->pigment) { add(&t, dark); add(&t, " "); }
        if (c->silver) add(&t, c->agouti ? "silver " : "smoke ");
        if (calico) { add(&t, "calico"); return (int)t.len; }
        if (c->agouti) { add(&t, pattern_words[c->pattern]); add(&t, "torbie"); }
        else add(&t, "tortoiseshell");
    } else if (c->agouti) {
        if (c->silver) { if (c->pigment || c->dilute) { add(&t, dark); add(&t, " "); } add(&t, "silver "); }
        else { add(&t, tabby[c->pigment][c->dilute]); add(&t, " "); }
        add(&t, pattern_words[c->pattern]);
        add(&t, "tabby");
    } else {
        add(&t, dark);
        if (c->silver) add(&t, " smoke");
    }
    if (c->white) add(&t, c->white == CK_HIGH_WHITE ? " on white" : " and white");
    return (int)t.len;
}

/* The colour code cat registries print on pedigrees (FIFe's EMS). */
int ck_coat_ems(const ck_coat* c, char* out, size_t cap) {
    static const char* const plain[3][2] = {{"n", "a"}, {"b", "c"}, {"o", "p"}};
    static const char* const tortie[3][2] = {{"f", "g"}, {"h", "j"}, {"q", "r"}};
    static const char* const patterns[] = {"", " 23", " 22", " 24", " 25"};
    static const char* const points[] = {"", " 31", " 32", " 33"};
    Text t = {out, cap, 0};
    if (cap) out[0] = '\0';
    if (c->white == CK_ALL_WHITE) { add(&t, "w"); return (int)t.len; }
    if (c->orange == CK_ORANGE) add(&t, c->dilute ? "e" : "d");
    else add(&t, (c->orange == CK_TORTIE ? tortie : plain)[c->pigment][c->dilute]);
    if (c->silver) add(&t, "s");
    if (c->white) add(&t, c->white_extent > 0.82f ? " 01" : c->white_extent >= 0.6f ? " 02" : c->white_extent >= 0.3f ? " 03" : " 09");
    if (c->agouti) add(&t, patterns[c->pattern]);
    add(&t, points[c->point]);
    return (int)t.len;
}

const char* ck_cat_name(ck_genome genome) {
    static const char* const names[] = {
        "Biscuit", "Pixel", "Miso", "Semicolon", "Olive", "Grep", "Tofu", "Walnut",
        "Malloc", "Pickle", "Juno", "Sprocket", "Mochi", "Banjo", "Null", "Clementine",
        "Pepper", "Awk", "Figaro", "Noodle", "Widget", "Hazel", "Kernel", "Dumpling",
        "Otto", "Segfault", "Plum", "Fennel", "Bash", "Marmalade", "Inky", "Tilde",
        "Radish", "Domino", "Yuzu", "Cron", "Waffle", "Poppy", "Sudo", "Truffle",
        "Mango", "Daemon", "Pesto", "Socks", "Quill", "Ramen", "Vim", "Button",
        "Gizmo", "Sesame", "Diff", "Peanut", "Nori", "Bramble", "Chmod", "Toast",
        "Lentil", "Moth", "Parsnip", "Beans", "Fig", "Static", "Turnip", "Zero"};
    return names[ck_mix(genome ^ UINT64_C(0x6e616d65)) >> 58];
}

/* ---------- fur ---------- */

static float lattice(int x, int y, int z, uint32_t salt) {
    uint32_t h = salt ^ (uint32_t)x * 0x8da6b343U ^ (uint32_t)y * 0xd8163841U ^ (uint32_t)z * 0xcb1ab31fU;
    h ^= h >> 15; h *= 0x2c1b3c6dU; h ^= h >> 12; h *= 0x297a2d39U; h ^= h >> 15;
    return (float)(h >> 8) * (2.0f / 16777216.0f) - 1.0f;
}

static float noise(float x, float y, float z, uint32_t salt) {
    float fx = floorf(x), fy = floorf(y), fz = floorf(z);
    int ix = (int)fx, iy = (int)fy, iz = (int)fz;
    float u = x - fx, v = y - fy, w = z - fz;
    u = u * u * (3.0f - 2.0f * u); v = v * v * (3.0f - 2.0f * v); w = w * w * (3.0f - 2.0f * w);
    float s = 0.0f;
    for (int i = 0; i < 8; i++) {
        float k = ((i & 1) ? u : 1.0f - u) * ((i & 2) ? v : 1.0f - v) * ((i & 4) ? w : 1.0f - w);
        s += k * lattice(ix + (i & 1), iy + ((i >> 1) & 1), iz + ((i >> 2) & 1), salt);
    }
    return s;
}

/* How far a patch of skin is from where pigment cells start out, along the
 * back. The last places they reach, paws, belly and bib, go white first. */
static float pigment_distance(ck_part part, float t, const float n[3]) {
    switch (part) {
        case CK_PART_BODY: return 0.40f - 0.42f * n[1] + 0.16f * ramp(0.55f, 1.0f, t) * (n[0] > 0.0f ? 1.0f + n[0] : 1.0f);
        case CK_PART_HEAD: return 0.36f - 0.34f * n[1] + 0.42f * ramp(0.42f, 0.0f, fabsf(n[2])) * ramp(0.1f, 0.8f, n[0]);
        case CK_PART_MUZZLE: return 0.84f;
        case CK_PART_EAR: return 0.02f;
        case CK_PART_FORE: return 0.58f + 0.42f * t;
        case CK_PART_HIND: return 0.42f + 0.56f * t;
        case CK_PART_TAIL: return 0.05f + (t > 0.93f ? 0.55f : 0.0f);
    }
    return 0.5f;
}

/* 1 on a dark mark, 0 on the ground between them. */
static float tabby_mark(const ck_coat* c, ck_part part, float t, const float n[3], const float p[3]) {
    float wob = noise(p[0] * 0.16f, p[1] * 0.16f, p[2] * 0.16f, c->salt ^ 0x51U);
    int bars = c->pattern != CK_TICKED || c->bars;
    switch (part) {
        case CK_PART_BODY: {
            float spine = n[1] > 0.9f ? 0.9f : 0.0f;
            if (c->pattern == CK_TICKED) return spine * 0.6f;
            float belly = ramp(-0.75f, -0.35f, n[1]);
            if (c->pattern == CK_BLOTCHED) {
                /* The oyster on the flank and the rings around it. */
                float dx = p[0] + 2.5f + wob * 2.0f, dy = (p[1] - 1.0f) * 1.25f;
                float ring = sinf(sqrtf(dx * dx + dy * dy) * 0.92f + 1.9f + wob);
                float shoulder = p[0] > 6.5f ? sinf(p[1] * 0.9f + p[0] * 0.5f) : ring;
                float mark = shoulder > 0.12f ? 1.0f : 0.0f;
                return (mark > spine ? mark : spine) * belly;
            }
            float stripe = sinf(p[0] * 1.18f + p[1] * 0.10f + wob * 1.5f);
            float mark = stripe > 0.22f ? 1.0f : 0.0f;
            float gap = sinf(p[1] * 0.95f + p[0] * 0.4f + wob * 3.0f);
            if (c->pattern == CK_SPOTTED && gap < 0.0f) mark = 0.0f;
            if (c->broken && gap < -0.72f) mark = 0.0f;
            return (mark > spine ? mark : spine) * belly;
        }
        case CK_PART_HEAD: {
            /* The M on the forehead runs back over the crown; two lines leave
             * the outer corner of each eye. */
            if (n[1] > 0.34f) return cosf(n[2] * 15.0f) > 0.25f ? (n[0] > -0.5f ? 1.0f : 0.8f) : 0.0f;
            if (fabsf(n[2]) > 0.66f) return sinf(n[1] * 13.0f + 1.0f) > 0.35f ? 0.9f : 0.0f;
            return 0.0f;
        }
        case CK_PART_FORE:
        case CK_PART_HIND: return bars && t < 0.9f && sinf(t * 21.0f + wob) > 0.25f ? 0.95f : 0.0f;
        case CK_PART_TAIL: return t > 0.86f ? 1.0f : bars && sinf(t * 30.0f) > 0.05f ? 1.0f : 0.0f;
        default: return 0.0f;
    }
}

ck_color ck_coat_at(const ck_coat* c, ck_part part, float t, const float n[3], const float p[3]) {
    if (c->white == CK_ALL_WHITE) return white_fur;

    /* A tortoiseshell is a mosaic: each patch of skin switched off one X.
     * White spotting thins the pigment cells early, so patches grow larger. */
    float f = c->white >= CK_LOW_WHITE ? 0.12f + 0.07f * (1.0f - c->white_extent) : 0.24f;
    float mosaic = noise(p[0] * f + 7.0f, p[1] * f, p[2] * f + (float)part * 3.1f, c->salt) +
                   0.5f * noise(p[0] * f * 2.3f, p[1] * f * 2.3f, p[2] * f * 2.3f, c->salt ^ 0x77U);
    int red = c->orange == CK_ORANGE || (c->orange == CK_TORTIE && mosaic > c->tortie_bias);

    float mark = tabby_mark(c, part, t, n, p);
    ck_color fur;
    if (red) {
        /* Orange hair always carries its tabby; without agouti it is fainter. */
        fur = blend(c->red_ground, c->red, c->agouti ? mark : 0.25f + 0.6f * mark);
    } else if (c->agouti) {
        fur = blend(c->dark_ground, c->dark, mark * 0.94f);
    } else {
        fur = c->dark;
        if (c->silver) {
            float under = part == CK_PART_BODY ? ramp(0.1f, -0.7f, n[1]) : part == CK_PART_HEAD ? 0.0f : 0.25f;
            fur = blend(fur, silver_ground, 0.55f * under + 0.08f);
        }
    }
    if ((red || c->agouti) && (part == CK_PART_MUZZLE || (part == CK_PART_BODY && n[1] < -0.45f)))
        fur = blend(fur, white_fur, part == CK_PART_MUZZLE ? 0.5f : 0.28f);

    if (c->point) {
        /* This enzyme only works in cool skin: ears, face, feet and tail. */
        float cool = 0.0f;
        switch (part) {
            case CK_PART_EAR: case CK_PART_TAIL: case CK_PART_MUZZLE: cool = 1.0f; break;
            case CK_PART_HEAD: cool = ramp(0.35f, 0.85f, n[0] - 0.35f * n[1]); break;
            case CK_PART_FORE: case CK_PART_HIND: cool = ramp(0.3f, 0.85f, t); break;
            case CK_PART_BODY: cool = 0.10f * ramp(0.2f, 1.0f, n[1]); break;
        }
        ck_color warm = blend(c->body_light, fur, red ? 0.12f : 0.07f);
        ck_color cold = blend(fur, c->body_light, c->point == CK_POINTED ? 0.10f : 0.04f);
        fur = blend(warm, cold, cool);
    }

    if (c->white) {
        float edge = 0.13f * noise(p[0] * 0.21f, p[1] * 0.21f, p[2] * 0.21f, c->salt ^ 0x1234U);
        if (pigment_distance(part, t, n) + edge > 1.0f - c->white_extent) fur = white_fur;
    }
    return fur;
}

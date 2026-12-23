#include "ck.h"

#include <math.h>
#include <string.h>

/* The page's door into the same C the terminal runs. JavaScript lays out the
 * page, reads the pointer and copies pixels; everything the cat is and does
 * happens on this side. */

#define EXPORT(name) __attribute__((export_name(#name))) name

enum { ROOMS = 6 };   /* the big window, then one small room per signal */

static struct { ck_room room; ck_cat cat; } stage[ROOMS];
static ck_pic pic;
static ck_cat loose;
static ck_world page;
static ck_moth moth;
static ck_shells shells;
static char text[4096];
static uint8_t acts[1440], reflexes[1440], strain[1440];
static ck_event events[64];

char* EXPORT(text_at)(void) { return text; }

static size_t length(const char* s) { size_t n = 0; while (n < sizeof(text) && s[n]) n++; return n; }

static ck_genome genome_in_text(void) {
    ck_genome g;
    return ck_genome_parse(text, length(text), &g) ? g : ck_genome_from_seed(19);
}

static size_t put(size_t at, const char* s) {
    while (*s && at + 1 < sizeof(text)) text[at++] = *s++;
    text[at] = '\0';
    return at;
}

static size_t put_n(size_t at, uint32_t n) {
    char b[12];
    int i = 11;
    b[i] = '\0';
    do { b[--i] = (char)('0' + n % 10U); n /= 10U; } while (n);
    return put(at, &b[i]);
}

/* ---------- who ---------- */

int EXPORT(cat_ok)(void) { ck_genome g; return ck_genome_parse(text, length(text), &g); }

/* In: a seed or code. Out: code, name, coat, registry code, sex, one per line. */
void EXPORT(cat_about)(void) {
    ck_genome g = genome_in_text();
    ck_coat c;
    char code[CK_CODE_LEN + 1], words[128], ems[32];
    ck_coat_from_genome(g, &c);
    ck_genome_code(g, code);
    ck_coat_describe(&c, words, sizeof(words));
    ck_coat_ems(&c, ems, sizeof(ems));
    size_t at = put(0, code);
    at = put(put(at, "\n"), ck_cat_name(g));
    at = put(put(at, "\n"), words);
    at = put(put(at, "\n"), ems);
    (void)put(put(at, "\n"), c.karyotype == CK_XX ? "queen" : c.karyotype == CK_XY ? "tom" : "xxy");
}

int EXPORT(gene)(int locus, int copy) {
    ck_genes g;
    if ((unsigned)locus >= CK_LOCI || !ck_genome_unpack(genome_in_text(), &g)) return 0;
    return g.a[locus][copy & 1];
}

int EXPORT(alleles)(int locus) { return ck_allele_count((ck_locus)locus); }
const char* EXPORT(allele)(int locus, int a) { return ck_allele_name((ck_locus)locus, a); }

/* Replaces the cat in text with the same cat, one allele different. Locus -1
 * changes its sex. */
void EXPORT(gene_set)(int locus, int copy, int value) {
    ck_genes g;
    ck_genome was = genome_in_text();
    if (!ck_genome_unpack(was, &g)) return;
    if (locus == -1) {
        g.karyotype = g.karyotype == CK_XX ? CK_XY : CK_XX;
        g.a[CK_LOCUS_O][1] = g.karyotype == CK_XY ? 0 : g.a[CK_LOCUS_O][0];
    } else if ((unsigned)locus < CK_LOCI && value >= 0 && value < ck_allele_count((ck_locus)locus)) {
        if (locus == CK_LOCUS_O && g.karyotype == CK_XY) copy = 0;
        g.a[locus][copy & 1] = (uint8_t)value;
    }
    ck_genome_code(ck_genome_pack(&g), text);
}

/* In: "queen tom". Out: one kitten code per line. Returns how many, -1 when
 * the first is not a queen, -2 when the second is not a fertile tom. */
static int pair_in_text(ck_genome* queen, ck_genome* tom) {
    size_t n = length(text), sp = 0;
    ck_genes g;
    while (sp < n && text[sp] != ' ') sp++;
    if (!ck_genome_parse(text, sp, queen) || sp >= n || !ck_genome_parse(text + sp + 1, n - sp - 1, tom)) return -3;
    (void)ck_genome_unpack(*queen, &g);
    if (g.karyotype != CK_XX) return -1;
    (void)ck_genome_unpack(*tom, &g);
    return g.karyotype == CK_XY ? 0 : -2;
}

int EXPORT(litter)(uint32_t number) {
    ck_genome q, t, k[CK_LITTER_MAX];
    int bad = pair_in_text(&q, &t);
    if (bad) return bad;
    int n = ck_litter(q, t, number, k);
    size_t at = 0;
    for (int i = 0; i < n; i++) { ck_genome_code(k[i], text + at); at += CK_CODE_LEN; at = put(at, "\n"); }
    return n;
}

/* In: "queen tom". Out: the commonest coats among many simulated kittens,
 * "count coat" per line. */
int EXPORT(odds)(int kittens) {
    static struct { uint32_t hash, count; ck_genome one; } seen[256];
    ck_genome q, t, k;
    int bad = pair_in_text(&q, &t), used = 0;
    if (bad) return bad;
    ck_rng r = {ck_mix(q ^ ck_mix(t))};
    for (int i = 0; i < kittens; i++) {
        char words[128];
        ck_coat c;
        (void)ck_cross(q, t, &r, &k);
        ck_coat_from_genome(k, &c);
        ck_coat_describe(&c, words, sizeof(words));
        uint32_t h = 2166136261U;
        for (char* p = words; *p; p++) h = (h ^ (uint8_t)*p) * 16777619U;
        int j = 0;
        while (j < used && seen[j].hash != h) j++;
        if (j == used) { if (used == 256) continue; seen[used].hash = h; seen[used].count = 0; seen[used].one = k; used++; }
        seen[j].count++;
    }
    size_t at = 0;
    for (int line = 0; line < 5; line++) {
        int best = -1;
        for (int j = 0; j < used; j++) if (seen[j].count && (best < 0 || seen[j].count > seen[best].count)) best = j;
        if (best < 0) break;
        char words[128];
        ck_coat c;
        ck_coat_from_genome(seen[best].one, &c);
        ck_coat_describe(&c, words, sizeof(words));
        at = put(put(put_n(at, seen[best].count), " "), words);
        at = put(at, "\n");
        seen[best].count = 0;
    }
    text[at] = '\0';
    for (int j = 0; j < used; j++) seen[j].count = 0;
    return used;
}

uint32_t EXPORT(next_seed)(uint32_t seed, int sex) { return ck_next_seed_of(seed, (ck_karyotype)sex); }

/* ---------- a picture of a cat ---------- */

static float light_x = -0.45f, light_y = -0.62f, warm = 1.0f;

void EXPORT(light)(float x, float y, float warmth) { light_x = x; light_y = y; warm = warmth; }

static ck_view view_for(float scale, float heading, float age) {
    ck_view v;
    ck_view_default(&v);
    v.w = CK_PIC_W; v.h = CK_PIC_H;
    v.ox = CK_PIC_W * 0.5f; v.oy = CK_PIC_H - 12.0f;
    v.scale = scale; v.heading = heading; v.age = age;
    float z = 0.6f, n = sqrtf(light_x * light_x + light_y * light_y + z * z);
    v.light.dir[0] = light_x / n; v.light.dir[1] = light_y / n; v.light.dir[2] = z / n;
    /* Lamplight close to the window, moonlight away from it. */
    v.light.key = (ck_color){0.86f + 0.26f * warm, 0.88f + 0.13f * warm, 1.06f - 0.20f * warm};
    v.light.fill = (ck_color){0.46f + 0.18f * warm, 0.48f + 0.10f * warm, 0.74f - 0.06f * warm};
    return v;
}

static int bounds[4];
int* EXPORT(pic_bounds)(void) { return bounds; }
uint8_t* EXPORT(pic_px)(void) { return pic.rgba; }

static void keep_bounds(void) { bounds[0] = pic.x0; bounds[1] = pic.y0; bounds[2] = pic.x1; bounds[3] = pic.y1; }

void EXPORT(portrait)(int pose, float heading, float age, float scale, float t) {
    ck_coat c;
    ck_pose p;
    ck_coat_from_genome(genome_in_text(), &c);
    ck_pose_get((ck_pose_id)pose, &p);
    p.v[P_CHEST_Y] += 0.2f * sinf(t * 2.2f);
    p.v[P_TAIL_YAW] += 0.12f * sinf(t * 1.1f);
    p.v[P_YAW] = 0.0f;
    float side = cosf(heading) < 0.0f ? -1.0f : 1.0f, out = (1.5708f - heading) * side;
    p.v[P_YAW] = out < -0.5f ? -0.5f : out > 1.5f ? 1.5f : out;
    if (sinf(heading) < -0.2f) p.v[P_YAW] = 0.0f;
    float blink = fmodf(t + (float)(c.salt & 7U), 4.3f);
    if (blink < 0.14f && pose != CK_POSE_CURL) p.v[P_LID] = 0.0f;
    ck_view v = view_for(scale, heading, age);
    ck_draw(&pic, &v, &c, &p);
    keep_bounds();
}

/* ---------- rooms ---------- */

void EXPORT(room_open)(int i, int cols, int rows) {
    ck_room* r = &stage[i].room;
    memset(r, 0, sizeof(*r));
    ck_room_layout(r, cols, rows);
    ck_cat_init(&stage[i].cat, genome_in_text());
    stage[i].cat.mind.duty = 1;
    ck_cat_place(&stage[i].cat, &r->world, 0, (float)cols);
    ck_cat_settle(&stage[i].cat, &r->world);
}

void EXPORT(room_signal)(int i, int signal) { stage[i].cat.signal = (uint8_t)signal; }
void EXPORT(room_act)(int i, int act) { ck_mind_do(&stage[i].cat.mind, (ck_act)act, 1e6f); }
void EXPORT(room_settle)(int i) { ck_cat_settle(&stage[i].cat, &stage[i].room.world); }

void EXPORT(room_step)(int i, float dt, float hour) { ck_room_step(&stage[i].room, &stage[i].cat, dt, hour); }

ck_px* EXPORT(room_draw)(int i, float hour, int cat_too) {
    ck_room* r = &stage[i].room;
    if (cat_too) ck_room_draw(r, &stage[i].cat, &pic, hour, 0.4f, 0);
    else {
        ck_cat away = stage[i].cat;
        away.x = -1000.0f;
        away.near = 0.0f;
        ck_room_draw(r, &away, &pic, hour, 0.4f, 0);
    }
    return r->px;
}

/* ---------- the loose cat ---------- */

void EXPORT(loose_open)(float x, float y, float heading) {
    ck_cat_init(&loose, genome_in_text());
    loose.x = x; loose.y = y;
    loose.heading = loose.heading_goal = heading;
    loose.mind.energy = 0.95f; loose.mind.boredom = 0.8f;
    ck_moth_init(&moth, x + 40.0f, y - 60.0f, 11);
    memset(&page, 0, sizeof(page));
}

/* Same body, different coat. */
void EXPORT(loose_coat)(void) { ck_coat_from_genome(genome_in_text(), &loose.coat); }

void EXPORT(page_clear)(void) { page.ledges = page.things = 0; }
void EXPORT(page_view)(float x0, float y0, float x1, float y1) { page.x0 = x0; page.y0 = y0; page.x1 = x1; page.y1 = y1; }

int EXPORT(page_ledge)(float x0, float x1, float y, int flags) {
    if (page.ledges >= CK_LEDGES) return -1;
    page.ledge[page.ledges] = (ck_ledge){x0, x1, y, flags};
    return page.ledges++;
}

int EXPORT(page_thing)(float x, float y, int ledge, int there) {
    if (page.things >= CK_THINGS) return -1;
    page.thing[page.things] = (ck_thing){x, y, ledge, there};
    return page.things++;
}

/* After the page is laid out again: stand on whatever is underfoot now. */
void EXPORT(loose_find_feet)(void) {
    int l = ck_ledge_below(&page, loose.x, loose.y - 8.0f);
    if (l < 0) l = 0;
    if (loose.motion == CK_ON_GROUND || loose.ledge >= page.ledges) {
        loose.ledge = l;
        loose.dest_ledge = -1;
        loose.motion = CK_ON_GROUND;
    }
}

void EXPORT(loose_place)(int ledge, float x) { ck_cat_place(&loose, &page, ledge, x); }
void EXPORT(loose_go)(int ledge, float x, float pace) { ck_cat_go(&loose, &page, ledge, x, pace); }
void EXPORT(loose_do)(int act, float seconds) { ck_mind_do(&loose.mind, (ck_act)act, seconds); }
void EXPORT(loose_settle)(void) { ck_cat_settle(&loose, &page); }
void EXPORT(loose_watched)(float w) { loose.mind.watched = w; }

void EXPORT(loose_pet)(void) { ck_mind_note(&loose.mind, &loose.temper, CK_NOTE_PET, 0, 0.0f); }

void EXPORT(moth_lead)(float x, float y, int led) {
    if (led) { moth.goal_x = x; moth.goal_y = y; }
    moth.led = led;
}

static float where[14];
/* x, y, heading, act, reflex, ledge, event, event index, moth x, moth y, wing, carrying, on the ground, vx */
float* EXPORT(loose_step)(float dt, float hour, float home_x, float home_y, int moth_out) {
    page.moth = moth_out;
    if (moth_out) {
        ck_moth_step(&moth, dt, home_x, home_y, 60.0f);
        page.moth_x = moth.x; page.moth_y = moth.y;
    }
    ck_cat_step(&loose, &page, dt, hour);
    where[0] = loose.x; where[1] = loose.y; where[2] = loose.heading;
    where[3] = loose.mind.act; where[4] = loose.mind.reflex; where[5] = (float)loose.ledge;
    where[6] = (float)loose.event; where[7] = (float)loose.event_index;
    where[8] = moth.x; where[9] = moth.y;
    where[10] = fmodf(moth.clock * 9.0f, 1.0f) < 0.5f ? 1.0f : 0.0f;
    where[11] = (float)loose.carrying;
    where[12] = loose.motion == CK_ON_GROUND ? 1.0f : 0.0f;
    where[13] = loose.vx;
    loose.event = CK_EV_NONE;
    return where;
}

void EXPORT(loose_draw)(float scale) {
    ck_view v = view_for(scale, loose.heading, 1.0f);
    ck_draw(&pic, &v, &loose.coat, &loose.now);
    keep_bounds();
    /* A rim of moonlight, or a black cat would be gone against the wall. */
    static uint8_t edge[CK_PIC_W * CK_PIC_H];
    int x0 = pic.x0 - 1, y0 = pic.y0 - 1, x1 = pic.x1 + 1, y1 = pic.y1 + 1;
    if (x0 < 1 || y0 < 1 || x1 >= CK_PIC_W || y1 >= CK_PIC_H) return;
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
            const uint8_t* p = &pic.rgba[(y * CK_PIC_W + x) * 4 + 3];
            edge[y * CK_PIC_W + x] = !p[0] && (p[4] || p[-4] || p[CK_PIC_W * 4]);
        }
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
            uint8_t* p = &pic.rgba[(y * CK_PIC_W + x) * 4];
            if (edge[y * CK_PIC_W + x]) { p[0] = 126; p[1] = 132; p[2] = 190; p[3] = 255; }
        }
    bounds[0] = x0; bounds[1] = y0; bounds[2] = x1; bounds[3] = y1;
}

/* ---------- shells ---------- */

void EXPORT(took_clear)(void) { memset(&shells, 0, sizeof(shells)); }
void EXPORT(took)(float seconds) { ck_shell_start(&shells, 1, 1); (void)ck_shell_end(&shells, 1, 1, 0, seconds); }

/* The number of seconds at which a running command starts to look stuck. */
int EXPORT(stuck_after)(void) {
    for (int t = 1; t <= 4 * 3600; t += t < 600 ? 1 : 10) if (ck_unusual(&shells, t)) return t;
    return 4 * 3600;
}

/* The real sentence and movement for a signal, one per line. */
void EXPORT(signal_words)(int signal) {
    ck_shells w;
    int64_t now = 100000;
    char words[160];
    memset(&w, 0, sizeof(w));
    ck_shell_start(&w, 1, now);
    if (signal == CK_WORKING) now += 40;
    if (signal == CK_STUCK) now += 20 * 60;
    if (signal == CK_WAITING) { (void)ck_shell_end(&w, 1, now, 0, 95.0f); now += 120; }
    if (signal == CK_FAILING) for (int i = 0; i < 3; i++) { ck_shell_start(&w, 1, now); (void)ck_shell_end(&w, 1, now, 1, 2.0f); }
    if (!ck_shell_words(&w, now, words, sizeof(words))) words[0] = '\0';
    size_t at = put(0, words);
    (void)put(put(at, "\n"), ck_signal_move(signal));
}

/* ---------- the corner of your eye ---------- */

static ck_eye_view eye;
static float left[CK_POOLS * 8];

void EXPORT(eye_open)(int i, float px_deg, float degrees) {
    ck_eye_open(&eye, stage[i].room.cols * 2, stage[i].room.rows * 4, px_deg, degrees);
}

int EXPORT(eye_step)(void) { return eye.step; }

/* One frame in; per pool out: x, y and radius in pixels, brightness, contrast,
 * flicker, movement across, movement up and down. */
float* EXPORT(eye_frame)(int i, int r, int g, int b) {
    float before[CK_FEATURES];
    memcpy(before, eye.sum, sizeof(before));
    ck_eye_frame(&eye, stage[i].room.px, CK_COLS * 2, (ck_px){(uint8_t)r, (uint8_t)g, (uint8_t)b, 255});
    float step = (float)eye.step;
    for (int p = 0; p < eye.pools; p++) {
        const float* a = &eye.sum[p * CK_POOL_STATS];
        const float* z = &before[p * CK_POOL_STATS];
        float v[8] = {eye.pool_x[p] * step, eye.pool_y[p] * step, eye.pool_r * step, a[0] - z[0], a[1] - z[1], a[2] - z[2], a[5] - z[5], a[6] - z[6]};
        memcpy(&left[p * 8], v, sizeof(v));
    }
    return left;
}

int EXPORT(eye_pools)(void) { return eye.pools; }

/* ---------- a day ---------- */

uint8_t* EXPORT(day_acts)(void) { return acts; }
uint8_t* EXPORT(day_strain)(void) { return strain; }
void EXPORT(day_event)(int i, int minute, int note, int status, int seconds) {
    if (i >= 0 && i < 64) events[i] = (ck_event){(uint16_t)minute, (uint8_t)note, (uint8_t)status, (uint16_t)seconds};
}
void EXPORT(day_run)(uint32_t salt, int count) { ck_day_run(genome_in_text(), salt, events, count < 64 ? count : 64, acts, reflexes, strain); }

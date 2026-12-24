/* Tests for everything that needs no terminal. Each one checks a fact about
 * cats, shells or files that the code could get wrong. */
#include "../src/ck.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures, checks;
#define CHECK(x) do { checks++; if (!(x)) { failures++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); } } while (0)
#define NEAR(a, b, e) CHECK(fabs((double)(a) - (double)(b)) <= (double)(e))

static ck_genome make(const char* edits, ck_karyotype sex) {
    /* A black shorthaired cat without white, then "locus copy allele" edits. */
    ck_genes g;
    memset(&g, 0, sizeof(g));
    g.a[CK_LOCUS_A][0] = g.a[CK_LOCUS_A][1] = 1;
    g.karyotype = (uint8_t)sex;
    for (const char* p = edits; *p; p += p[3] ? 4 : 3) g.a[p[0] - 'a'][p[1] - '0'] = (uint8_t)(p[2] - '0');
    return ck_genome_pack(&g);
}

static const char* coat(ck_genome g) {
    static char words[128];
    ck_coat c;
    ck_coat_from_genome(g, &c);
    ck_coat_describe(&c, words, sizeof(words));
    return words;
}

static const char* ems(ck_genome g) {
    static char words[32];
    ck_coat c;
    ck_coat_from_genome(g, &c);
    ck_coat_ems(&c, words, sizeof(words));
    return words;
}

/* Loci as letters: a O, b B, c D, d A, e T, f Ti, g Sp, h I, i W, j C, k L */
static void test_genetics(void) {
    CHECK(!strcmp(coat(make("", CK_XY)), "black"));
    CHECK(!strcmp(coat(make("c01 c11", CK_XY)), "blue"));
    CHECK(!strcmp(coat(make("c01", CK_XY)), "black"));                       /* one copy of dilute hides */
    CHECK(!strcmp(coat(make("b01 b12", CK_XY)), "chocolate"));               /* b over b' */
    CHECK(!strcmp(coat(make("b02 b12 c01 c11", CK_XY)), "fawn"));
    CHECK(!strcmp(coat(make("d00", CK_XY)), "brown mackerel tabby"));
    CHECK(!strcmp(coat(make("d00 e01 e11", CK_XY)), "brown classic tabby"));
    CHECK(!strcmp(coat(make("d00 e01 e11 f01", CK_XY)), "brown ticked tabby"));  /* ticked hides classic */
    CHECK(!strcmp(coat(make("a01", CK_XY)), "orange mackerel tabby"));       /* non-agouti cannot hide it on orange */
    CHECK(!strcmp(coat(make("a01", CK_XX)), "tortoiseshell"));
    CHECK(!strcmp(coat(make("a01", CK_XXY)), "tortoiseshell"));
    CHECK(!strcmp(coat(make("a01 a11", CK_XX)), "orange mackerel tabby"));
    CHECK(!strcmp(coat(make("a01 d00", CK_XX)), "mackerel torbie"));
    CHECK(!strcmp(coat(make("a01 i01 l07 l17", CK_XX)), "calico"));
    CHECK(!strcmp(coat(make("a01 d00 c01 c11 i02", CK_XY)), "white"));       /* W covers everything */
    CHECK(!strcmp(coat(make("j02 j12", CK_XY)), "seal point"));
    CHECK(!strcmp(coat(make("k01 k11", CK_XY)), "longhaired black"));
    CHECK(!strcmp(coat(make("h01", CK_XY)), "black smoke"));
    CHECK(!strcmp(ems(make("d00 e01 e11 h01", CK_XY)), "ns 22"));
    CHECK(!strcmp(ems(make("a01 c01 c11", CK_XX)), "g"));
    CHECK(!strcmp(ems(make("j02 j12", CK_XY)), "n 33"));

    /* Codes round trip, and a tom cannot carry a second orange. */
    for (uint32_t s = 0; s < 20000; s++) {
        ck_genome g = ck_genome_from_seed(s), back = 0;
        char code[CK_CODE_LEN + 1];
        ck_genome_code(g, code);
        if (!ck_genome_parse(code, strlen(code), &back) || back != g) { CHECK(0 && "code round trip"); break; }
    }
    ck_genome g;
    CHECK(ck_genome_parse("123", 3, &g) && g == ck_genome_from_seed(123));
    CHECK(ck_genome_parse("4294967295", 10, &g));
    CHECK(!ck_genome_parse("4294967296", 10, &g));
    CHECK(!ck_genome_parse("", 0, &g));
    CHECK(!ck_genome_parse("-1", 2, &g));
    CHECK(!ck_genome_parse("zzzzzzzzzzzzz", 13, &g));

    /* In a big population four in five orange cats are toms, and every
     * tortoiseshell has two X chromosomes. */
    int orange = 0, orange_toms = 0, tortie = 0, tortie_xy = 0;
    for (uint32_t s = 0; s < 60000; s++) {
        ck_coat c;
        ck_coat_from_genome(ck_genome_from_seed(s), &c);
        if (c.orange == CK_ORANGE) { orange++; orange_toms += c.karyotype != CK_XX; }
        if (c.orange == CK_TORTIE) { tortie++; tortie_xy += c.karyotype == CK_XY; }
    }
    NEAR((double)orange_toms / orange, 0.80, 0.015);
    CHECK(tortie > 5000 && tortie_xy == 0);
}

static void test_kittens(void) {
    ck_rng r = {5};
    /* Orange queen, black tom: every son orange, every daughter tortoiseshell. */
    ck_genome q = make("a01 a11", CK_XX), t = make("", CK_XY), k;
    for (int i = 0; i < 2000; i++) {
        CHECK(ck_cross(q, t, &r, &k));
        ck_coat c;
        ck_coat_from_genome(k, &c);
        CHECK(c.orange == (c.karyotype == CK_XX ? CK_TORTIE : CK_ORANGE));
    }
    /* Two black carriers of dilute: a quarter of the kittens are blue. */
    q = make("c01", CK_XX); t = make("c11", CK_XY);
    int blue = 0, girls = 0;
    for (int i = 0; i < 40000; i++) {
        (void)ck_cross(q, t, &r, &k);
        ck_coat c;
        ck_coat_from_genome(k, &c);
        blue += c.dilute;
        girls += c.karyotype == CK_XX;
    }
    NEAR(blue / 40000.0, 0.25, 0.01);
    NEAR(girls / 40000.0, 0.50, 0.01);
    CHECK(!ck_cross(t, q, &r, &k));
    CHECK(!ck_cross(q, make("a01", CK_XXY), &r, &k));   /* two X toms are sterile */
    ck_genome a[CK_LITTER_MAX], b[CK_LITTER_MAX];
    int n = ck_litter(q, t, 3, a);
    CHECK(n >= 2 && n <= CK_LITTER_MAX && ck_litter(q, t, 3, b) == n && !memcmp(a, b, sizeof(ck_genome) * (size_t)n));
}

static void test_days(void) {
    enum { CATS = 60, DAYS = 12 };
    double total[CK_ACTS] = {0}, hour_active[24] = {0};
    int meals = 0, naps = 0, longest = 0;
    for (uint32_t s = 0; s < CATS; s++) {
        ck_mind m;
        ck_temper t;
        ck_genome g = ck_genome_from_seed(s);
        ck_temper_from_genome(g, &t);
        ck_mind_init(&m, g);
        int last = -1, awake = 0;
        for (int i = 0; i < (DAYS + 2) * 1440; i++) {
            float h = fmodf((float)i / 60.0f, 24.0f);
            ck_mind_step(&m, &t, 60.0f, h);
            const float drives[] = {m.energy, m.hunger, m.boredom, m.lonely, m.itch, m.trust, m.nerves, m.strain, m.relief};
            for (size_t d = 0; d < sizeof(drives) / sizeof(drives[0]); d++)
                if (!(drives[d] >= 0.0f && drives[d] <= 1.0f)) CHECK(0 && "a drive left 0..1");
            if (i < 2880) continue;
            total[m.act] += 1;
            if (m.act != CK_SLEEP && m.act != CK_LOAF) hour_active[(int)h] += 1;
            if (m.act != last) { meals += m.act == CK_EAT; naps += m.act == CK_SLEEP; }
            last = m.act;
            awake = m.act == CK_SLEEP ? 0 : awake + 1;
            if (awake > longest) longest = awake;
        }
    }
    double per = CATS * DAYS;
    double sleep = total[CK_SLEEP] / per / 60.0;
    printf("  simulated cats sleep %.1f h a day in %.1f naps, eat %.1f times, wash %.0f min, longest awake %.1f h\n",
           sleep, naps / per, meals / per, total[CK_GROOM] / per, longest / 60.0);
    CHECK(sleep >= 12.0 && sleep <= 18.0);
    CHECK(naps / per >= 6.0 && naps / per <= 24.0);
    CHECK(meals / per >= 5.0 && meals / per <= 16.0);
    CHECK(longest < 8 * 60);
    /* Dawn and dusk are busier than noon and the small hours. */
    double dawn = hour_active[5] + hour_active[6], dusk = hour_active[18] + hour_active[19];
    double noon = hour_active[12] + hour_active[13], night = hour_active[1] + hour_active[2];
    CHECK(dawn > 1.4 * noon && dusk > 1.4 * noon && dawn > 1.4 * night && dusk > 1.4 * night);
    for (int a = 0; a < CK_ACTS; a++) if (a != CK_GIFT) CHECK(total[a] > 0);
}

static void test_reactions(void) {
    int came = 0, came_anyway = 0;
    for (uint32_t s = 0; s < 200; s++) {
        for (int bad = 0; bad < 2; bad++) {
            ck_mind m;
            ck_temper t;
            ck_genome g = ck_genome_from_seed(s);
            ck_temper_from_genome(g, &t);
            ck_mind_init(&m, g);
            for (int i = 0; i < 400; i++) ck_mind_step(&m, &t, 60.0f, 14.0f);
            for (int i = 0; i < 4; i++) { ck_mind_note(&m, &t, CK_NOTE_EXIT, bad, 5.0f); ck_mind_step(&m, &t, 60.0f, 14.0f); }
            int here = m.act == CK_COMPANY || m.act == CK_KNEAD;
            if (bad) came += here; else came_anyway += here;
        }
    }
    CHECK(came > 150 && came > 3 * came_anyway);

    ck_mind m;
    ck_temper t = {1, 1, 1, 1, 1};
    ck_mind_init(&m, 1);
    ck_mind_note(&m, &t, CK_NOTE_EXIT, 130, 5.0f);       /* Ctrl-C is not a failure */
    CHECK(m.tally.failed == 0 && m.tally.streak == 0);
    float before = m.trust;
    for (int i = 0; i < 5; i++) { ck_mind_note(&m, &t, CK_NOTE_PET, 0, 0); ck_mind_step(&m, &t, 4.0f, 12.0f); }
    CHECK(m.trust > before);
    for (int i = 0; i < 40; i++) ck_mind_note(&m, &t, CK_NOTE_PET, 0, 0);
    CHECK(m.reflex == CK_ANNOYED);
}

static void finish(ck_shells* w, uint32_t id, int64_t* now, int status, int seconds) {
    ck_shell_start(w, id, *now);
    *now += seconds;
    ck_shell_end(w, id, *now, status, (float)seconds);
}

static void test_shells(void) {
    ck_shells w;
    memset(&w, 0, sizeof(w));
    int64_t now = 1000000, since;
    int n, known;
    for (int i = 0; i < 40; i++) finish(&w, 7, &now, 0, 1);
    for (int i = 0; i < 20; i++) finish(&w, 7, &now, 0, 100 + i);
    /* The last build took two minutes and the prompt is sitting there. */
    CHECK(ck_shell_signal(&w, now + 1, &n, &known, &since) == CK_QUIET);
    CHECK(ck_shell_signal(&w, now + 20, &n, &known, &since) == CK_WAITING && n == 1 && known == 1);
    ck_shell_start(&w, 7, now + 30);
    CHECK(ck_shell_signal(&w, now + 31, &n, &known, &since) == CK_QUIET);
    CHECK(ck_shell_signal(&w, now + 130, &n, &known, &since) == CK_WORKING);
    CHECK(ck_shell_signal(&w, now + 30 + 1200, &n, &known, &since) == CK_STUCK);   /* 20 min; builds take 2 */
    ck_shell_end(&w, 7, now + 1300, 1, 10);
    CHECK(ck_shell_signal(&w, now + 1301, &n, &known, &since) == CK_QUIET);        /* one failure is just a failure */
    ck_shell_start(&w, 7, now + 1302);
    ck_shell_end(&w, 7, now + 1310, 1, 8);
    CHECK(ck_shell_signal(&w, now + 1311, &n, &known, &since) == CK_FAILING);
    /* An agent that asks outranks everything, and a second shell counts. */
    ck_shell_ask(&w, 9, now + 1312);
    CHECK(ck_shell_signal(&w, now + 1313, &n, &known, &since) == CK_WAITING && n == 1 && known == 2);
    ck_shell_drop(&w, 9);
    CHECK(!ck_shell_end(&w, 9, now + 1313, 0, 4000));   /* nobody said it started */
    CHECK(ck_shell_signal(&w, now + 1313, &n, &known, &since) == CK_FAILING && known == 1);
    /* More shells than slots: the oldest gives way. */
    for (uint32_t i = 100; i < 130; i++) ck_shell_start(&w, i, now + 2000 + i);
    (void)ck_shell_signal(&w, now + 2200, &n, &known, &since);
    CHECK(known == CK_SESSIONS);
}

/* Log-normal command times for one kind of day, in seconds. */
static float typical(ck_rng* r, int kind) {
    float u = ck_randf(r) + 1e-6f, v = ck_randf(r);
    float z = sqrtf(-2.0f * logf(u)) * cosf(6.2831853f * v);
    if (ck_randf(r) < 0.85f) return expf(0.0f + 1.0f * z);       /* ls, git, tests of one file */
    return expf((kind == 0 ? 3.7f : kind == 1 ? 5.0f : 6.8f) + 0.5f * z);   /* 40 s, 2.5 min or 15 min builds */
}

/* A hang is noticed sooner than with a fixed timeout that raises as few false
 * alarms, whatever kind of day it is. */
static void test_stuck(void) {
    static const int fixed[] = {120, 300, 600, 1800, 3600};
    printf("  stuck detector, false alarms per 1000 commands and seconds until a hang is noticed\n");
    for (int kind = 0; kind < 3; kind++) {
        ck_rng r = {(uint64_t)kind + 1};
        ck_shells w;
        memset(&w, 0, sizeof(w));
        for (int i = 0; i < 400; i++) { ck_shell_start(&w, 1, 1); (void)ck_shell_end(&w, 1, 1, 0, typical(&r, kind)); }
        int notice = 1;
        while (!ck_unusual(&w, notice)) notice++;
        int wrong = 0, late[5] = {0};
        for (int i = 0; i < 20000; i++) {
            float t = typical(&r, kind);
            wrong += t >= (float)notice;
            for (int f = 0; f < 5; f++) late[f] += t >= (float)fixed[f];
        }
        printf("    %-15s learned %4d s (%.1f)", kind == 0 ? "40 s builds" : kind == 1 ? "2.5 min builds" : "15 min builds", notice, wrong / 20.0);
        for (int f = 0; f < 5; f++) printf(", fixed %d s (%.1f)", fixed[f], late[f] / 20.0);
        puts("");
        CHECK(wrong / 20.0 < 12.0);
        for (int f = 0; f < 5; f++) if (late[f] <= wrong) CHECK(notice <= fixed[f]);
    }
}

static void test_state(void) {
    ck_state s, back;
    memset(&s, 0, sizeof(s));
    s.genome = ck_genome_from_seed(31);
    strcpy(s.name, "Chmod");
    s.born = 1700000000; s.seen = 1700000500;
    ck_mind_init(&s.mind, s.genome);
    s.mind.trust = 0.41234f;
    s.mind.tally.failed = 9;
    ck_shell_start(&s.shells, 4321, 1700000400);
    ck_shell_start(&s.shells, 4322, 1700000310);
    ck_shell_end(&s.shells, 4322, 1700000400, 1, 90);
    char text[CK_STATE_MAX], again[CK_STATE_MAX];
    int n = ck_state_write(&s, text);
    CHECK(n > 0 && n < 900);
    CHECK(ck_state_read(&back, text, (size_t)n));
    CHECK(back.genome == s.genome && !strcmp(back.name, "Chmod") && back.seen == s.seen && back.mind.tally.failed == 9);
    NEAR(back.mind.trust, 0.41234, 1e-4);
    CHECK(back.shells.session[0].start == 1700000400 && back.shells.session[1].streak == 1);
    CHECK(ck_state_write(&back, again) == n && !memcmp(text, again, (size_t)n));
    CHECK(!ck_state_read(&back, "hello", 5));
    CHECK(!ck_state_read(&back, "ckitty 2\nname x\n", 16));

    /* The largest file there can be still fits. */
    for (uint32_t i = 0; i < CK_SESSIONS; i++) s.shells.session[i] = (ck_session){UINT32_MAX - i, INT64_MAX, INT64_MAX, 10000000U, 1000000U, 1};
    for (int i = 0; i < CK_BUCKETS; i++) s.shells.took[i] = 1000000U;
    CHECK(ck_state_write(&s, text) > 0);

    /* Away for five hours: the cat has lived them. */
    ck_state_read(&back, again, (size_t)n);
    ck_state_catch_up(&back, s.seen + 5 * 3600, 0);
    CHECK(back.seen == s.seen + 5 * 3600);
    CHECK(back.mind.act_time < 5 * 3600);
    ck_state_catch_up(&back, 5, 0);            /* a clock set backwards */
    CHECK(back.seen == 5);

    CHECK(ck_name_ok("Miso") && !ck_name_ok("") && !ck_name_ok("a\nb") && !ck_name_ok("abcdefghijklmnopqrstuvwxyz"));
    NEAR(ck_hour(1700000000, 0), 22.222, 0.01);
    CHECK(ck_day_number(1700000000, 0) == 19675);
    CHECK(ck_day_number(19676LL * 86400 + 3 * 3600, 0) == 19675 && ck_day_number(19676LL * 86400 + 5 * 3600, 0) == 19676);
}

/* Planted paws must not slide: while the cat walks, a paw on the ground moves
 * backwards under the body exactly as fast as the body moves forward. */
static void test_walking(void) {
    ck_cat c;
    ck_world w;
    memset(&w, 0, sizeof(w));
    w.ledges = 1;
    w.ledge[0] = (ck_ledge){0, 2000, 100, CK_HOME};
    w.x1 = 2000; w.y1 = 101;
    ck_cat_init(&c, ck_genome_from_seed(3));
    ck_cat_place(&c, &w, 0, 100);
    c.mind.act = CK_ROAM; c.mind.act_min = 1e6f;
    ck_cat_step(&c, &w, 1.0f / 60.0f, 12);
    ck_cat_go(&c, &w, 0, 1500, 24);
    double slide = 0;
    int planted = 0;
    float last_x = 0, last_paw = 0;
    int was_down = 0;
    for (int i = 0; i < 1200; i++) {
        ck_cat_step(&c, &w, 1.0f / 60.0f, 12);
        int down = c.goal.v[P_FR_Y] == 0.0f && fabsf(c.vx) > 20.0f;
        float paw = c.goal.v[P_FR_X];
        if (down && was_down) { slide += fabs((double)((c.x - last_x) + (paw - last_paw))); planted++; }
        was_down = down; last_x = c.x; last_paw = paw;
    }
    CHECK(planted > 200);
    NEAR(slide / planted, 0, 0.02);
}

/* Whatever the world and the clock do, the cat stays drawable and in place. */
static void test_anywhere(void) {
    static ck_room room;
    static ck_pic pic;
    ck_rng r = {77};
    for (uint32_t s = 0; s < 40; s++) {
        ck_cat c;
        memset(&room, 0, sizeof(room));
        ck_room_layout(&room, 1 + ck_randn(&r, 170), 1 + ck_randn(&r, 70));
        room.world.moth = ck_randn(&r, 2);
        ck_cat_init(&c, ck_genome_from_seed(s));
        ck_cat_place(&c, &room.world, 0, 30);
        for (int i = 0; i < 1500; i++) {
            if (i % 97 == 0) c.signal = (uint8_t)ck_randn(&r, CK_SIGNALS);
            if (i % 61 == 0) ck_mind_do(&c.mind, (ck_act)ck_randn(&r, CK_ACTS), 0);
            if (i % 211 == 0) ck_room_layout(&room, 1 + ck_randn(&r, 170), 1 + ck_randn(&r, 70));
            ck_room_step(&room, &c, 0.004f + 0.09f * ck_randf(&r), 24.0f * ck_randf(&r));
            if (i % 25 == 0) ck_room_draw(&room, &c, &pic, 12, 0.3f, i % 2);
        }
        CHECK(isfinite(c.x) && isfinite(c.y) && c.ledge >= 0 && c.ledge < CK_LEDGES);
        for (int i = 0; i < P_COUNT; i++) CHECK(isfinite(c.now.v[i]));
        CHECK(pic.balls <= CK_MAX_BALLS);
    }
}

static void test_cells(void) {
    ck_px a = {200, 10, 10, 255}, b = {10, 10, 200, 255}, o = {0, 0, 0, 0};
    ck_cell c;
    ck_cell_blocks((ck_px[8]){a, a, a, a, b, b, b, b}, &c);
    CHECK((c.glyph == 0x2584 && c.ink.b == 200 && c.paper.r == 200) || (c.glyph == 0x2580 && c.ink.r == 200 && c.paper.b == 200));
    ck_cell_blocks((ck_px[8]){o, a, o, a, o, o, o, o}, &c);
    CHECK(c.glyph == 0x259d && c.paper.a == 0);
    ck_cell_blocks((ck_px[8]){o, o, o, o, o, o, o, o}, &c);
    CHECK(c.glyph == ' ' && c.ink.a == 0);
    ck_cell_blocks((ck_px[8]){a, a, a, a, a, a, a, a}, &c);
    CHECK(c.glyph == 0x2588);
    CHECK(ck_color_256((ck_px){255, 0, 0, 255}) == 196 && ck_color_256((ck_px){128, 128, 128, 255}) == 244);
    char u[4];
    CHECK(ck_utf8(0x2588, u) == 3 && !memcmp(u, "\xe2\x96\x88", 3));
}

int main(void) {
    static const struct { const char* name; void (*run)(void); } tests[] = {
        {"coat genetics", test_genetics}, {"kittens", test_kittens}, {"days", test_days}, {"reactions", test_reactions},
        {"shells", test_shells}, {"stuck detector", test_stuck}, {"state file", test_state}, {"walking", test_walking},
        {"anywhere", test_anywhere}, {"cells", test_cells}};
    for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); i++) {
        int before = failures;
        tests[i].run();
        printf("%s %s\n", failures == before ? "ok  " : "FAIL", tests[i].name);
    }
    printf("%d checks, %d failed\n", checks, failures);
    return failures != 0;
}

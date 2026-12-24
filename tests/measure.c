/* Can the five signals be told apart without looking?
 *
 * Plays each signal with many different cats, shows two-second glimpses to
 * the model of peripheral vision in glimpse.c, and counts how often it names
 * the right one. Three plainer displays get the same treatment.
 *
 *   measure          table
 *   measure --json   the numbers the web page and README quote
 *   measure --tune   the cat only
 *   measure --fresh  clips that no design decision has seen
 *   measure --check  exit 1 if the cat drops below the line
 */
#include "../src/ck.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define COLS 40
#define ROWS 16
#define FPS 12          /* coarse: at this rate a running cat moves several pixels between looks */
#define TRAIN 40
#define TEST 40
#define WEBER 0.25f
#define PX_DEG 0.09f   /* half a character cell, 8 px wide at 0.233 mm, seen from 60 cm */

static ck_room room;
static ck_pic pic;
static ck_cat cat;
/* One clip is drawn once and looked at from every angle, and for less time. */
enum { VIEWS = 7, AT_30 = 2, HALF_SECOND = 5, ONE_SECOND = 6 };
static const float angle[VIEWS] = {10.0f, 20.0f, 30.0f, 45.0f, 60.0f, 30.0f, 30.0f};
static const float seconds[VIEWS] = {2.0f, 2.0f, 2.0f, 2.0f, 2.0f, 0.5f, 1.0f};
static ck_eye_view eye[VIEWS];
static float train[VIEWS][TRAIN * CK_CLASSES][CK_FEATURES], test[VIEWS][TEST * CK_CLASSES][CK_FEATURES];
static uint8_t train_label[TRAIN * CK_CLASSES], test_label[TEST * CK_CLASSES];

typedef enum { CAT, WORD, DOT, PANE } Display;
static const char* const display_names[] = {"cat", "word", "dot", "pane"};

/* 5x7 letters for the status words, one byte per row. */
static const struct { char c; uint8_t row[7]; } letters[] = {
    {'a', {0, 0, 14, 1, 15, 17, 15}}, {'c', {0, 0, 14, 16, 16, 17, 14}}, {'e', {0, 0, 14, 17, 31, 16, 14}},
    {'f', {6, 9, 8, 28, 8, 8, 8}}, {'g', {0, 15, 17, 17, 15, 1, 14}}, {'i', {4, 0, 12, 4, 4, 4, 14}},
    {'k', {16, 16, 18, 20, 24, 20, 18}}, {'l', {12, 4, 4, 4, 4, 4, 14}}, {'n', {0, 0, 22, 25, 17, 17, 17}},
    {'o', {0, 0, 14, 17, 17, 17, 14}}, {'q', {0, 0, 13, 19, 15, 1, 1}}, {'r', {0, 0, 22, 25, 16, 16, 16}},
    {'s', {0, 0, 14, 16, 14, 1, 30}}, {'t', {8, 8, 28, 8, 8, 9, 6}}, {'u', {0, 0, 17, 17, 17, 19, 13}},
    {'w', {0, 0, 17, 17, 21, 21, 10}}};

static const ck_px flags[CK_CLASSES] = {
    {90, 90, 96, 255}, {70, 130, 220, 255}, {230, 180, 60, 255}, {220, 70, 60, 255}, {80, 190, 110, 255}};

static void look(int w, int h, float px_deg) {
    for (int v = 0; v < VIEWS; v++) ck_eye_open(&eye[v], w, h, px_deg, angle[v]);
}

static void show(int f, const ck_px* px, int stride, ck_px back) {
    for (int v = 0; v < VIEWS; v++) if ((float)f < seconds[v] * FPS) ck_eye_frame(&eye[v], px, stride, back);
}

static void glimpse(Display d, int signal, uint32_t seed, int light_theme) {
    ck_px back = light_theme ? (ck_px){250, 248, 242, 255} : (ck_px){22, 20, 28, 255};
    ck_rng r = {ck_mix(seed)};
    int frames = 2 * FPS;
    if (d == CAT) {
        memset(&room, 0, sizeof(room));
        ck_room_layout(&room, COLS, ROWS);
        ck_cat_init(&cat, ck_genome_from_seed(seed));
        cat.mind.duty = 1;
        cat.signal = (uint8_t)signal;
        float hour = 24.0f * ck_randf(&r);
        /* A quiet cat is caught in the middle of whatever it does all day. */
        for (int i = 600 + ck_randn(&r, 1440); i > 0; i--) ck_mind_step(&cat.mind, &cat.temper, 60.0f, hour);
        ck_cat_place(&cat, &room.world, 0, (float)COLS * 2.0f * ck_randf(&r));
        for (int i = 180 + ck_randn(&r, 120); i > 0; i--) ck_room_step(&room, &cat, 1.0f / 30.0f, hour);
        look(COLS * 2, ROWS * 4, PX_DEG);
        for (int f = 0; f < frames; f++) {
            for (int i = 0; i < 4; i++) ck_room_step(&room, &cat, 1.0f / (FPS * 4.0f), hour);
            ck_room_draw(&room, &cat, &pic, hour, 0.3f, 0);
            show(f, room.px, CK_COLS * 2, back);
        }
    } else if (d == WORD || d == DOT) {
        /* One text row: a cell is 8 by 16 screen pixels. */
        static ck_px line[16][64];
        memset(line, 0, sizeof(line));
        ck_px ink = light_theme ? (ck_px){40, 36, 44, 255} : (ck_px){220, 214, 204, 255};
        if (d == WORD) {
            const char* w = ck_signal_name(signal);
            for (int i = 0; w[i] && i < 8; i++)
                for (size_t k = 0; k < sizeof(letters) / sizeof(letters[0]); k++)
                    if (letters[k].c == w[i])
                        for (int y = 0; y < 14; y++) for (int x = 0; x < 5; x++)
                            if (letters[k].row[y / 2] >> (4 - x) & 1) line[y + 1][i * 8 + x + 1] = ink;
        } else {
            for (int y = 0; y < 16; y++) for (int x = 0; x < 8; x++) line[y][x] = flags[signal];
        }
        look(64, 16, PX_DEG / 4.0f);
        for (int f = 0; f < frames; f++) show(f, &line[0][0], 64, back);
    } else {
        static ck_px pane[ROWS * 4][COLS * 2];
        for (int y = 0; y < ROWS * 4; y++) for (int x = 0; x < COLS * 2; x++) pane[y][x] = flags[signal];
        look(COLS * 2, ROWS * 4, PX_DEG);
        for (int f = 0; f < frames; f++) show(f, &pane[0][0], COLS * 2, back);
    }
}

/* The eye never trains on these clips, but the movements were chosen while
 * looking at scores on them. --fresh uses others, to check for that. */
static uint32_t test_seed = 500000;

static void collect(Display d, int light) {
    int n = 0, m = 0;
    for (int c = 0; c < CK_CLASSES; c++) {
        for (int i = 0; i < TRAIN; i++, n++) {
            glimpse(d, c, (uint32_t)(1000 + n * 7), light);
            train_label[n] = (uint8_t)c;
            for (int v = 0; v < VIEWS; v++) (void)ck_eye_close(&eye[v], train[v][n]);
        }
        for (int i = 0; i < TEST; i++, m++) {
            glimpse(d, c, test_seed + (uint32_t)m * 13U, light);
            test_label[m] = (uint8_t)c;
            for (int v = 0; v < VIEWS; v++) (void)ck_eye_close(&eye[v], test[v][m]);
        }
    }
}

/* Red against green is stat 7 of each pool; about one man in twelve sees
 * little of it. */
static void hide_red(void) {
    for (int v = 0; v < VIEWS; v++) {
        for (int i = 0; i < TRAIN * CK_CLASSES; i++) for (int k = 7; k < CK_FEATURES; k += CK_POOL_STATS) train[v][i][k] = 0.0f;
        for (int i = 0; i < TEST * CK_CLASSES; i++) for (int k = 7; k < CK_FEATURES; k += CK_POOL_STATS) test[v][i][k] = 0.0f;
    }
}

static float score(int v, int confusion[CK_CLASSES][CK_CLASSES]) {
    static ck_observer o;
    ck_rng r = {99};
    ck_observer_train(&o, &train[v][0][0], train_label, TRAIN * CK_CLASSES, CK_FEATURES, WEBER, &r);
    memset(confusion, 0, sizeof(int) * CK_CLASSES * CK_CLASSES);
    int right = 0, n = 0;
    for (int again = 0; again < 5; again++)
        for (int i = 0; i < TEST * CK_CLASSES; i++, n++) {
            int g = ck_observer_guess(&o, test[v][i], WEBER, &r);
            confusion[test_label[i]][g]++;
            right += g == test_label[i];
        }
    return (float)right / (float)n;
}

static void row(const char* name, const float v[5], int json) {
    if (json) printf("  \"%s\": [", name); else printf("%-20s", name);
    for (int a = 0; a < 5; a++) printf(json ? "%s%.3f" : "%s%5.0f%%", json && a ? ", " : "", json ? (double)v[a] : 100.0 * (double)v[a]);
    puts(json ? "]," : "");
}

int main(int argc, char** argv) {
    int json = argc > 1 && strcmp(argv[1], "--json") == 0, check = argc > 1 && strcmp(argv[1], "--check") == 0;
    int tune = argc > 1 && strcmp(argv[1], "--tune") == 0;
    if (argc > 1 && strcmp(argv[1], "--fresh") == 0) test_seed = 9000000;
    int conf[CK_CLASSES][CK_CLASSES], keep[CK_CLASSES][CK_CLASSES];
    float v[5], half = 0.0f, one = 0.0f;
    if (json) printf("{\n  \"pane\": [%d, %d],\n  \"weber\": %.2f,\n  \"clips\": %d,\n  \"angles\": [10, 20, 30, 45, 60],\n", COLS, ROWS, (double)WEBER, TEST * CK_CLASSES);
    else if (!check) printf("%-20s   10     20     30     45     60 degrees\n", "");
    for (int d = CAT; d <= (tune ? CAT : PANE); d++) {
        collect((Display)d, 0);
        for (int no_red = 0; no_red < 2; no_red++) {
            if (no_red) hide_red();
            for (int a = 0; a < 5; a++) {
                v[a] = score(a, conf);
                if (d == CAT && !no_red && a == AT_30) memcpy(keep, conf, sizeof(keep));
            }
            if (d == CAT && !no_red) { half = score(HALF_SECOND, conf); one = score(ONE_SECOND, conf); }
            if (check) {
                int worst = TEST * 5;
                for (int c = 0; c < CK_CLASSES; c++) if (keep[c][c] < worst) worst = keep[c][c];
                double w = 100.0 * worst / (TEST * 5.0);
                printf("30 degrees, 2 s: %.0f%% right, worst signal %.0f%%\n", 100.0 * (double)v[AT_30], w);
                return v[AT_30] >= 0.70f && w >= 45.0 ? 0 : 1;   /* a floor under what it does today */
            }
            char name[40];
            (void)snprintf(name, sizeof(name), "%s%s", display_names[d], no_red ? "_no_red_green" : "");
            row(name, v, json);
        }
    }
    if (!tune) collect(CAT, 1);
    float paper = score(AT_30, conf);
    if (json) printf("  \"cat_at_30_half_second\": %.3f,\n  \"cat_at_30_one_second\": %.3f,\n  \"cat_at_30_light_terminal\": %.3f,\n  \"signals\": [", (double)half, (double)one, (double)paper);
    else printf("\ncat at 30 degrees: %.0f%% from 0.5 s, %.0f%% from 1 s, %.0f%% on a light terminal\n\n%-9s", 100.0 * (double)half, 100.0 * (double)one, 100.0 * (double)paper, "");
    for (int c = 0; c < CK_CLASSES; c++) printf(json ? "%s\"%s\"" : "%s%9s", json && c ? ", " : "", ck_signal_name(c));
    printf(json ? "],\n  \"confusion_at_30\": [" : "\n");
    for (int c = 0; c < CK_CLASSES; c++) {
        if (json) printf("%s[", c ? ", " : ""); else printf("%-9s", ck_signal_name(c));
        for (int k = 0; k < CK_CLASSES; k++) printf(json ? "%s%d" : "%s%9d", json && k ? ", " : "", keep[c][k]);
        printf(json ? "]" : "\n");
    }
    if (json) puts("]\n}");
    return 0;
}

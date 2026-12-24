/* Everything ckitty reads that it did not write itself: the state file, cat
 * codes from links and arguments, and bytes from the terminal.
 *
 * With clang's libFuzzer:   make fuzz-libfuzzer
 * Without it:               make fuzz, a small mutating driver of its own */
#include "../src/ck.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MUST(x) do { if (!(x)) { fprintf(stderr, "broken: %s\n", #x); abort(); } } while (0)

static void fuzz_state(const char* p, size_t n) {
    ck_state s, again;
    char text[CK_STATE_MAX], twice[CK_STATE_MAX];
    if (!ck_state_read(&s, p, n)) return;
    /* Whatever came in, what comes out is sane, readable and stable. */
    MUST(s.mind.energy >= 0 && s.mind.energy <= 1 && s.mind.trust >= 0 && s.mind.trust <= 1);
    MUST((unsigned)s.mind.act < CK_ACTS && ck_name_ok(s.name));
    int len = ck_state_write(&s, text);
    MUST(len > 0);
    MUST(ck_state_read(&again, text, (size_t)len));
    MUST(ck_state_write(&again, twice) == len && !memcmp(text, twice, (size_t)len));
    ck_state_catch_up(&s, s.seen + 40000, 3600);
    MUST(isfinite(s.mind.hunger));
    ck_signal g = ck_shell_signal(&s.shells, s.seen, NULL, NULL, NULL);
    MUST((unsigned)g < CK_SIGNALS);
    (void)ck_shell_words(&s.shells, s.seen, text, 40);
    ck_day_words(&s.mind, s.name, 12, text, 40);
    MUST(memchr(text, 0, 40));
}

static void fuzz_code(const char* p, size_t n) {
    ck_genome g, back;
    char code[CK_CODE_LEN + 1], words[128];
    ck_coat c;
    if (!ck_genome_parse(p, n, &g)) return;
    ck_genome_code(g, code);
    MUST(ck_genome_parse(code, strlen(code), &back) && back == g);
    ck_coat_from_genome(g, &c);
    ck_coat_describe(&c, words, sizeof(words));
    MUST(*words);
}

static void fuzz_input(const char* p, size_t n) {
    size_t at = 0, used;
    ck_input in;
    /* A copy of the exact size, so a read past the end is caught. */
    char* b = malloc(n ? n : 1);
    if (!b) return;
    memcpy(b, p, n);
    while ((used = ck_input_next(b + at, n - at, &in)) > 0) { at += used; MUST(at <= n); MUST(in.x >= -1 && in.x <= 100009); }
    free(b);
}

int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size);
int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size < 1) return 0;
    const char* p = (const char*)data + 1;
    size--;
    if (data[0] % 3 == 0) fuzz_state(p, size);
    else if (data[0] % 3 == 1) fuzz_code(p, size);
    else fuzz_input(p, size);
    return 0;
}

#ifdef FUZZ_DRIVER
int main(int argc, char** argv) {
    long rounds = argc > 1 ? strtol(argv[1], NULL, 10) : 200000;
    static uint8_t seed[3][CK_STATE_MAX + 1], work[CK_STATE_MAX * 2 + 1];
    size_t len[3];
    ck_state s;
    memset(&s, 0, sizeof(s));
    s.genome = ck_genome_from_seed(31);
    memcpy(s.name, "Miso", 5);
    s.born = s.seen = 1700000000;
    ck_mind_init(&s.mind, s.genome);
    ck_shell_start(&s.shells, 77, 1699999000);
    seed[0][0] = 0; len[0] = 1 + (size_t)ck_state_write(&s, (char*)seed[0] + 1);
    seed[1][0] = 1; memcpy(seed[1] + 1, "301rha9051n01", 13); len[1] = 14;
    seed[2][0] = 2; memcpy(seed[2] + 1, "\x1b[<35;10;20M\x1b[<0;4;5mq\x1b[A\x1b", 27); len[2] = 28;
    ck_rng r = {2026};
    for (long i = 0; i < rounds; i++) {
        int k = ck_randn(&r, 3);
        size_t n = len[k];
        memcpy(work, seed[k], n);
        for (int e = 1 + ck_randn(&r, 8); e > 0 && n > 1; e--) {
            size_t at = 1 + (size_t)ck_randn(&r, (int)n - 1), span = 1 + (size_t)ck_randn(&r, 24);
            if (span > n - at) span = n - at;
            switch (ck_randn(&r, 5)) {
                case 0: work[at] = (uint8_t)ck_randn(&r, 256); break;
                case 1: work[at] = (uint8_t)"0123456789 -;M\n\x1b["[ck_randn(&r, 17)]; break;
                case 2: memmove(work + at, work + at + span, n - at - span); n -= span; break;
                case 3: if (n + span <= sizeof(work)) { memmove(work + at + span, work + at, n - at); n += span; } break;
                default: n = at; break;
            }
        }
        (void)LLVMFuzzerTestOneInput(work, n);
    }
    printf("fuzz: %ld mutated inputs, nothing broke\n", rounds);
    return 0;
}
#endif

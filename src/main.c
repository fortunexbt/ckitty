#define _DEFAULT_SOURCE
#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L

#include "ck.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#define VERSION "2.0.0"

static ck_room room;
static ck_pic pic;

/* ---------- the state file ---------- */

static int make_parents(char* path) {
    for (char* p = path + 1; *p; p++) {
        if (*p != '/') continue;
        *p = '\0';
        if (mkdir(path, 0700) != 0 && errno != EEXIST) { *p = '/'; return 0; }
        *p = '/';
    }
    return 1;
}

static int state_path(char* out, size_t cap) {
    const char* file = getenv("CKITTY_STATE");
    const char* xdg = getenv("XDG_STATE_HOME");
    const char* home = getenv("HOME");
    int n;
    if (file && *file) n = snprintf(out, cap, "%s", file);
    else if (xdg && *xdg == '/') n = snprintf(out, cap, "%s/ckitty/cat", xdg);
    else if (home && *home) n = snprintf(out, cap, "%s/.local/state/ckitty/cat", home);
    else return 0;
    return n > 0 && (size_t)n < cap;
}

static int64_t now_s(void) { return (int64_t)time(NULL); }

static int32_t utc_offset(void) {
    time_t t = time(NULL);
    struct tm local;
    if (!localtime_r(&t, &local)) return 0;
    return (int32_t)local.tm_gmtoff;
}

static float now_hour(void) { return ck_hour(now_s(), utc_offset()); }

static double clock_s(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static void new_state(ck_state* s, ck_genome genome) {
    memset(s, 0, sizeof(*s));
    s->genome = genome;
    const char* name = ck_cat_name(genome);
    memcpy(s->name, name, strlen(name) + 1);
    s->born = s->seen = now_s();
    ck_mind_init(&s->mind, genome);
    ck_mind_new_day(&s->mind, ck_day_number(s->seen, utc_offset()));
}

/* Opens and locks the file. The lock lasts until the descriptor closes. */
static int state_open(int create) {
    char path[1024];
    if (!state_path(path, sizeof(path))) return -1;
    if (create && !make_parents(path)) return -1;
    int fd = open(path, (create ? O_RDWR | O_CREAT : O_RDONLY) | O_CLOEXEC, 0600);
    if (fd < 0) return -1;
    if (flock(fd, create ? LOCK_EX : LOCK_SH) != 0) { close(fd); return -1; }
    return fd;
}

static int state_load(int fd, ck_state* s) {
    char text[CK_STATE_MAX];
    ssize_t n = pread(fd, text, sizeof(text), 0);
    return n > 0 && ck_state_read(s, text, (size_t)n);
}

static int state_save(int fd, const ck_state* s) {
    char text[CK_STATE_MAX];
    int n = ck_state_write(s, text);
    if (n <= 0) return 0;
    return pwrite(fd, text, (size_t)n, 0) == n && ftruncate(fd, n) == 0;
}

/* A file that exists but is not ours is left alone. */
static int state_empty(int fd) {
    struct stat st;
    return fstat(fd, &st) == 0 && st.st_size == 0;
}

static ck_genome chance_genome(void) {
    uint32_t seed = (uint32_t)now_s() ^ (uint32_t)getpid() * 2654435761U;
    int fd = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
    if (fd >= 0) {
        uint32_t r;
        if (read(fd, &r, sizeof(r)) == (ssize_t)sizeof(r)) seed = r;
        close(fd);
    }
    return ck_genome_from_seed(seed);
}

/* ---------- arguments ---------- */

static int fail(const char* what, const char* arg) {
    fprintf(stderr, "ckitty: %s%s%s\n", what, arg ? ": " : "", arg ? arg : "");
    return 2;
}

static int parse_cat(const char* text, ck_genome* out) { return ck_genome_parse(text, strlen(text), out); }

static uint32_t parse_pid(const char* text) {
    char* end;
    if (!text || *text < '0' || *text > '9') return 0;
    errno = 0;
    unsigned long v = strtoul(text, &end, 10);
    return *end || errno || v > INT32_MAX ? 0 : (uint32_t)v;
}

static uint32_t env_pid(const char* name) { return parse_pid(getenv(name)); }

static ck_color_mode color_mode(int is_tty) {
    const char* no = getenv("NO_COLOR");
    const char* term = getenv("TERM");
    const char* more = getenv("COLORTERM");
    if ((no && *no) || !is_tty || !term || strcmp(term, "dumb") == 0) return CK_COLOR_NONE;
    if (more && (strstr(more, "truecolor") || strstr(more, "24bit"))) return CK_COLOR_TRUE;
    if (strstr(term, "256color") || strstr(term, "kitty") || strstr(term, "ghostty") || strstr(term, "direct")) return CK_COLOR_256;
    return CK_COLOR_NONE;
}

static int utf8_locale(void) {
    const char* v = getenv("LC_ALL");
    if (!v || !*v) v = getenv("LC_CTYPE");
    if (!v || !*v) v = getenv("LANG");
    return v && (strstr(v, "UTF-8") || strstr(v, "utf8") || strstr(v, "UTF8") || strstr(v, "utf-8"));
}

static void usage(FILE* f) {
    fputs(
        "ckitty " VERSION ", a cat that lives in your terminal\n\n"
        "  ckitty                     sit with your cat\n"
        "  ckitty --day               one sentence on how your day is going\n"
        "  ckitty --line [zsh|bash]   the cat, prompt sized\n"
        "  ckitty --once              print the cat as it is now and leave\n"
        "  ckitty --card [CAT]        coat, genes and drives\n\n"
        "Let it watch your shells (when a command starts, its exit status, how long it took):\n"
        "  eval \"$(ckitty --hook zsh)\"      also bash and fish\n"
        "  ckitty --hook claude             the same for Claude Code, as settings to paste\n"
        "  ckitty --hook git > .git/hooks/post-commit && chmod +x .git/hooks/post-commit\n"
        "  ckitty --note start|wait|bye PID, or STATUS SECONDS PID   for anything else\n\n"
        "Then keep ckitty open in a pane at the edge of your screen:\n"
        "  quiet     it keeps to itself\n"
        "  working   it runs from side to side\n"
        "  stuck     it chases its tail, close up\n"
        "  failing   it jumps on the spot\n"
        "  waiting   it comes to the glass and pats it\n"
        "  ckitty --show SIGNAL       see one of them now\n\n"
        "Cats. CAT is a seed such as 123, or a 13 character code:\n"
        "  ckitty --seed CAT          visit a cat without keeping it\n"
        "  ckitty --adopt CAT         make it yours; the old file is kept as cat.old\n"
        "  ckitty --name NAME         rename your cat\n"
        "  ckitty --litter QUEEN TOM [N]   their Nth litter of kittens\n"
        "  ckitty --forget            delete the state file\n\n"
        "Plain output:\n"
        "  ckitty --dump [--seed CAT] [sit|sleep|play|walk] [--frame N]\n"
        "  --ascii                    letters only; NO_COLOR does the same\n"
        "  --quiet                    no words under the cat\n"
        "  --still                    no animation, one pose per signal\n"
        "  -h, --help    -v, --version\n\n"
        "While you sit with it: move the mouse to lead the moth, space to pet,\n"
        "m moth, c card, ? keys, q quit.\n", f);
}

#define HOOK_NOTE \
    "# Tells the cat when a command starts, its exit status and how many seconds it\n" \
    "# took. The command itself is never read.\n"

static const char* const hook_zsh =
    "# ckitty hook for zsh.\n" HOOK_NOTE
    "zmodload zsh/datetime\n"
    "[[ $CKITTY_SHELL == $$ ]] || export CKITTY_OUTER=$CKITTY_SHELL CKITTY_SHELL=$$\n"
    "_ckitty_start() { _ckitty_t=$EPOCHREALTIME; ckitty --note start $$ >/dev/null 2>&1 </dev/null }\n"
    "_ckitty_done() {\n"
    "  local s=$?\n"
    "  [[ -n $_ckitty_t ]] || return 0\n"
    "  ckitty --note $s $(( EPOCHREALTIME - _ckitty_t )) $$ >/dev/null 2>&1 </dev/null\n"
    "  unset _ckitty_t\n"
    "}\n"
    "preexec_functions+=(_ckitty_start)\n"
    "precmd_functions=(_ckitty_done $precmd_functions)\n";

static const char* const hook_bash =
    "# ckitty hook for bash 4.4 or newer.\n" HOOK_NOTE
    "[ \"$CKITTY_SHELL\" = $$ ] || export CKITTY_OUTER=$CKITTY_SHELL CKITTY_SHELL=$$\n"
    "_ckitty_n=\n"
    "PS0='${_ckitty_n:$((_ckitty_t=SECONDS+1,0)):0}$(ckitty --note start $$ >/dev/null 2>&1 </dev/null)'\"$PS0\"\n"
    "_ckitty_done() {\n"
    "  local s=$?\n"
    "  [ -n \"$_ckitty_t\" ] || return $s\n"
    "  ckitty --note \"$s\" \"$((SECONDS + 1 - _ckitty_t))\" $$ >/dev/null 2>&1 </dev/null\n"
    "  unset _ckitty_t\n"
    "  return $s\n"
    "}\n"
    "PROMPT_COMMAND=\"_ckitty_done${PROMPT_COMMAND:+;$PROMPT_COMMAND}\"\n";

static const char* const hook_fish =
    "# ckitty hook for fish.\n" HOOK_NOTE
    "if test \"$CKITTY_SHELL\" != $fish_pid\n"
    "    set -gx CKITTY_OUTER $CKITTY_SHELL\n"
    "    set -gx CKITTY_SHELL $fish_pid\n"
    "end\n"
    "function _ckitty_start --on-event fish_preexec\n"
    "    ckitty --note start $fish_pid >/dev/null 2>&1 </dev/null\n"
    "end\n"
    "function _ckitty_done --on-event fish_postexec\n"
    "    set -l s $status\n"
    "    ckitty --note $s (math $CMD_DURATION / 1000) $fish_pid >/dev/null 2>&1 </dev/null\n"
    "end\n";

/* Four moments, one process number. The prompt and the reply go to the hook's
 * standard input, which ckitty does not open. */
static const char* const hook_claude =
    "{\n"
    "  \"hooks\": {\n"
    "    \"UserPromptSubmit\": [{\"hooks\": [{\"type\": \"command\", \"command\": \"ckitty --note start $PPID </dev/null\"}]}],\n"
    "    \"Notification\": [{\"hooks\": [{\"type\": \"command\", \"command\": \"ckitty --note wait $PPID </dev/null\"}]}],\n"
    "    \"Stop\": [{\"hooks\": [{\"type\": \"command\", \"command\": \"ckitty --note wait $PPID </dev/null\"}]}],\n"
    "    \"SessionEnd\": [{\"hooks\": [{\"type\": \"command\", \"command\": \"ckitty --note bye $PPID </dev/null\"}]}]\n"
    "  }\n"
    "}\n";

static const char* const hook_git =
    "#!/bin/sh\n"
    "# ckitty: tells the cat that a commit happened. Not which one, not where.\n"
    "ckitty --note commit >/dev/null 2>&1 &\n";

/* ---------- output ---------- */

static char out[1 << 20];
static size_t out_len;

static void flush_out(void) {
    size_t at = 0;
    while (at < out_len) {
        ssize_t n = write(STDOUT_FILENO, out + at, out_len - at);
        if (n < 0) {
            if (errno == EINTR) continue;
            if (errno == EAGAIN) { struct pollfd p = {STDOUT_FILENO, POLLOUT, 0}; (void)poll(&p, 1, 100); continue; }
            break;
        }
        at += (size_t)n;
    }
    out_len = 0;
}

static void emit(const char* s, size_t n) {
    if (out_len + n > sizeof(out)) flush_out();
    if (n > sizeof(out)) return;
    memcpy(out + out_len, s, n);
    out_len += n;
}

static void emits(const char* s) { emit(s, strlen(s)); }

static int same_px(ck_px a, ck_px b) { return a.a == b.a && (!a.a || (a.r == b.r && a.g == b.g && a.b == b.b)); }

static void style(ck_px ink, ck_px paper, ck_color_mode mode) {
    char b[64];
    int n;
    if (mode == CK_COLOR_NONE) return;
    if (!ink.a) emits("\x1b[39m");
    else {
        n = mode == CK_COLOR_TRUE ? snprintf(b, sizeof(b), "\x1b[38;2;%d;%d;%dm", ink.r, ink.g, ink.b)
                                  : snprintf(b, sizeof(b), "\x1b[38;5;%dm", ck_color_256(ink));
        emit(b, (size_t)n);
    }
    if (!paper.a) emits("\x1b[49m");
    else {
        n = mode == CK_COLOR_TRUE ? snprintf(b, sizeof(b), "\x1b[48;2;%d;%d;%dm", paper.r, paper.g, paper.b)
                                  : snprintf(b, sizeof(b), "\x1b[48;5;%dm", ck_color_256(paper));
        emit(b, (size_t)n);
    }
}

static ck_cell shown[CK_COLS * CK_ROWS];
static int shown_ok;

/* Sends only the cells that changed since the last frame. */
static void present(ck_color_mode mode) {
    emits("\x1b[?2026h");
    ck_px ink = {0}, paper = {0};
    int styled = 0;
    for (int y = 0; y < room.rows; y++) {
        int at = -1;
        for (int x = 0; x < room.cols; x++) {
            const ck_cell* c = &room.cell[y * CK_COLS + x];
            ck_cell* s = &shown[y * CK_COLS + x];
            if (shown_ok && c->glyph == s->glyph && same_px(c->ink, s->ink) && same_px(c->paper, s->paper)) continue;
            if (at != x) {
                char b[32];
                int n = snprintf(b, sizeof(b), "\x1b[%d;%dH", y + 1, x + 1);
                emit(b, (size_t)n);
            }
            if (!styled || !same_px(ink, c->ink) || !same_px(paper, c->paper)) {
                style(c->ink, c->paper, mode);
                ink = c->ink; paper = c->paper;
                styled = 1;
            }
            char g[4];
            emit(g, ck_utf8(c->glyph, g));
            *s = *c;
            at = x + 1;
        }
    }
    if (mode != CK_COLOR_NONE) emits("\x1b[0m");
    emits("\x1b[?2026l");
    shown_ok = 1;
    flush_out();
}

/* Prints the picture where the cursor is, without taking over the screen. */
static void print_pic(ck_color_mode mode, int ascii) {
    int x0 = pic.x0 & ~1, y0 = pic.y0 & ~3;
    for (int y = y0; y < pic.y1; y += 4) {
        ck_px ink = {0}, paper = {0};
        int gap = 0, styled = 0;
        for (int x = x0; x < pic.x1; x += 2) {
            ck_px b[8];
            for (int i = 0; i < 8; i++) {
                int py = y + i / 2, px = x + i % 2;
                const uint8_t* p = py < CK_PIC_H && px < CK_PIC_W ? &pic.rgba[(py * CK_PIC_W + px) * 4] : NULL;
                b[i] = p ? (ck_px){p[0], p[1], p[2], p[3]} : (ck_px){0, 0, 0, 0};
            }
            ck_cell c;
            if (ascii) {
                uint32_t face = ck_ascii_face(&pic, x, y);
                ck_cell_ascii(b, &c);
                if (face) c.glyph = face;
            } else ck_cell_blocks(b, &c);
            if (c.glyph == ' ') { gap++; continue; }
            if (gap && styled && paper.a) { emits("\x1b[49m"); paper.a = 0; }
            while (gap > 0) { emits(" "); gap--; }
            if (!styled || !same_px(ink, c.ink) || !same_px(paper, c.paper)) {
                style(c.ink, c.paper, ascii ? CK_COLOR_NONE : mode);
                ink = c.ink; paper = c.paper; styled = 1;
            }
            char g[4];
            emit(g, ck_utf8(c.glyph, g));
        }
        if (styled && !ascii && mode != CK_COLOR_NONE) emits("\x1b[0m");
        emits("\n");
    }
    flush_out();
}

/* ---------- pictures without a session ---------- */

static void still_life(ck_cat* cat, const ck_state* s) {
    ck_world w;
    memset(&w, 0, sizeof(w));
    w.ledges = 1;
    w.ledge[0] = (ck_ledge){0.0f, 400.0f, 100.0f, CK_COZY | CK_HOME | CK_BOWL | CK_VIEW};
    w.x1 = 400.0f; w.y1 = 101.0f;
    ck_cat_init(cat, s->genome);
    cat->mind = s->mind;
    ck_cat_place(cat, &w, 0, 200.0f);
    ck_cat_settle(cat, &w);
}

static void draw_cat(const ck_cat* cat) {
    ck_view v;
    ck_view_default(&v);
    v.w = 100; v.h = 80; v.ox = 50.0f; v.oy = 72.0f;
    v.heading = cat->heading;
    v.age = cat->age;
    ck_draw(&pic, &v, &cat->coat, &cat->now);
}

static int do_dump(ck_genome genome, const char* pose, uint64_t frame, ck_color_mode mode, int ascii) {
    ck_state s;
    new_state(&s, genome);
    ck_act act = CK_WATCH;
    if (strcmp(pose, "sleep") == 0) act = CK_SLEEP;
    else if (strcmp(pose, "play") == 0) act = CK_PLAY;
    else if (strcmp(pose, "walk") == 0) act = CK_ROAM;
    ck_mind_do(&s.mind, act, 1e6f);
    ck_cat cat;
    ck_world w;
    memset(&w, 0, sizeof(w));
    w.ledges = 1;
    w.ledge[0] = (ck_ledge){0.0f, 4000.0f, 100.0f, CK_COZY | CK_HOME};
    w.x1 = 4000.0f; w.y1 = 101.0f;
    ck_cat_init(&cat, genome);
    cat.mind = s.mind;
    ck_cat_place(&cat, &w, 0, 2000.0f);
    if (act == CK_PLAY) { w.moth = 1; w.moth_x = 2036.0f; w.moth_y = 66.0f; }
    if (act == CK_ROAM) ck_cat_go(&cat, &w, 0, 3900.0f, 22.0f);
    else ck_cat_settle(&cat, &w);
    uint64_t steps = frame % 9000U + (act == CK_PLAY || act == CK_ROAM ? 45U : 0U);
    for (uint64_t i = 0; i < steps; i++) ck_cat_step(&cat, &w, 1.0f / 30.0f, 12.0f);
    draw_cat(&cat);
    print_pic(mode, ascii);
    return 0;
}

static void gene_row(const ck_genes* g, ck_locus l, const char* note) {
    char pair[16];
    int alone = l == CK_LOCUS_O && g->karyotype == CK_XY;
    (void)snprintf(pair, sizeof(pair), "%s %s", ck_allele_name(l, g->a[l][0]), alone ? "Y" : ck_allele_name(l, g->a[l][1]));
    printf("  %-10s %-7s %s\n", ck_locus_name(l), pair, note);
}

static int do_card(const ck_state* s, ck_color_mode mode, int ascii, int with_drives) {
    ck_cat cat;
    still_life(&cat, s);
    draw_cat(&cat);
    print_pic(mode, ascii);
    char words[128], ems[32], code[CK_CODE_LEN + 1];
    ck_genes g;
    (void)ck_genome_unpack(s->genome, &g);
    ck_coat_describe(&cat.coat, words, sizeof(words));
    ck_coat_ems(&cat.coat, ems, sizeof(ems));
    ck_genome_code(s->genome, code);
    printf("\n%s, a %s %s\n", s->name, words, g.karyotype == CK_XX ? "queen" : g.karyotype == CK_XY ? "tom" : "tom with two X chromosomes");
    printf("registry code %s, cat code %s\n\n", ems, code);
    static const char* const notes[] = {
        "on X; two different copies make a tortoiseshell", "black, chocolate or cinnamon", "two d thin black to blue, orange to cream",
        "two a hide the tabby, except on orange", "two mc swirl the stripes", "one Ti hides the pattern",
        "breaks stripes into spots", "one I bleaches the undercoat", "one ws adds white, two add a lot, W paints it all",
        "cs only colours cool skin", "two l grow a long coat"};
    for (int l = CK_LOCUS_O; l <= CK_LOCUS_L; l++) gene_row(&g, (ck_locus)l, notes[l]);
    if (with_drives) {
        const struct { const char* name; float v; } bars[] = {
            {"energy", s->mind.energy}, {"hunger", s->mind.hunger}, {"boredom", s->mind.boredom},
            {"lonely", s->mind.lonely}, {"needs a wash", s->mind.itch}, {"trust in you", s->mind.trust}, {"your strain", s->mind.strain}};
        puts("");
        for (size_t i = 0; i < sizeof(bars) / sizeof(bars[0]); i++) {
            printf("  %-13s", bars[i].name);
            for (int k = 0; k < 20; k++) putchar(k < (int)(bars[i].v * 20.0f + 0.5f) ? '#' : '.');
            putchar('\n');
        }
    }
    return 0;
}

static int do_litter(const char* a, const char* b, uint32_t number) {
    ck_genome queen, tom, kitten[CK_LITTER_MAX];
    if (!parse_cat(a, &queen)) return fail("not a cat", a);
    if (!parse_cat(b, &tom)) return fail("not a cat", b);
    ck_genes q, t;
    (void)ck_genome_unpack(queen, &q);
    (void)ck_genome_unpack(tom, &t);
    if (q.karyotype != CK_XX) {
        fprintf(stderr, "ckitty: the first cat has to be a queen, and %s is a tom", a);
        if (strlen(a) != CK_CODE_LEN) fprintf(stderr, ". The next queen is %u", ck_next_seed_of((uint32_t)strtoul(a, NULL, 10), CK_XX));
        fputs(".\n", stderr);
        return 2;
    }
    if (t.karyotype != CK_XY) {
        fprintf(stderr, "ckitty: the second cat has to be a fertile tom, and %s is not", b);
        if (strlen(b) != CK_CODE_LEN) fprintf(stderr, ". The next tom is %u", ck_next_seed_of((uint32_t)strtoul(b, NULL, 10), CK_XY));
        fputs(".\n", stderr);
        return 2;
    }
    int n = ck_litter(queen, tom, number, kitten);
    for (int i = -2; i < n; i++) {
        ck_genome g = i == -2 ? queen : i == -1 ? tom : kitten[i];
        ck_coat c;
        char words[128], code[CK_CODE_LEN + 1];
        ck_coat_from_genome(g, &c);
        ck_coat_describe(&c, words, sizeof(words));
        ck_genome_code(g, code);
        printf("%s%-7s %s  %-11s %s\n", i == 0 ? "\n" : "", i == -2 ? "queen" : i == -1 ? "tom" : c.karyotype == CK_XX ? "girl" : "boy",
               code, ck_cat_name(g), words);
    }
    return 0;
}

/* ---------- the session ---------- */

static struct termios saved;
static int raw_on;
static volatile sig_atomic_t quit_now, resized = 1;

static void on_signal(int sig) {
    if (sig == SIGWINCH) resized = 1; else quit_now = 1;
}

static void screen_off(void) {
    if (!raw_on) return;
    raw_on = 0;
    out_len = 0;
    emits("\x1b[?1003l\x1b[?1006l\x1b[0m\x1b[?25h\x1b[?1049l");
    flush_out();
    (void)tcsetattr(STDIN_FILENO, TCSAFLUSH, &saved);
}

static int screen_on(void) {
    if (tcgetattr(STDIN_FILENO, &saved) != 0) return 0;
    struct termios t = saved;
    t.c_lflag &= ~(tcflag_t)(ICANON | ECHO);
    t.c_iflag &= ~(tcflag_t)(IXON | ICRNL);
    t.c_cc[VMIN] = 0;
    t.c_cc[VTIME] = 0;
    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &t) != 0) return 0;
    raw_on = 1;
    (void)atexit(screen_off);
    struct sigaction a;
    memset(&a, 0, sizeof(a));
    a.sa_handler = on_signal;
    (void)sigaction(SIGINT, &a, NULL);
    (void)sigaction(SIGTERM, &a, NULL);
    (void)sigaction(SIGHUP, &a, NULL);
    (void)sigaction(SIGWINCH, &a, NULL);
    emits("\x1b[?1049h\x1b[?25l\x1b[2J\x1b[?1003h\x1b[?1006h");
    return 1;
}

static float moon_phase(int64_t now) {
    /* New moon of 6 January 2000, 18:14 UTC, and the mean synodic month. */
    double m = (double)(now - 947182440) / 2551442.877;
    m -= (double)(int64_t)m;
    return (float)(m < 0 ? m + 1.0 : m);
}

static int over_cat(const ck_cat* c, int col, int row) {
    float x = (float)col * 2.0f + 1.0f - c->x, y = c->y - ((float)row * 4.0f + 2.0f);
    return x > -20.0f && x < 24.0f && y > -2.0f && y < 44.0f;
}

static void help(ck_room* r) {
    static const char* const lines[] = {
        "mouse   lead the moth", "space   pet the cat (or click it)", "m       let the moth in or out",
        "c       genes and drives", "h       hide the words", "q       leave"};
    int x = 3, y = 2;
    for (int i = 0; i < 6; i++) ck_room_text(r, x, y + i, lines[i], (ck_px){214, 204, 190, 255});
}

static void card(ck_room* r, const ck_state* s, const ck_cat* c) {
    char b[160], words[128], code[CK_CODE_LEN + 1];
    ck_genes g;
    (void)ck_genome_unpack(s->genome, &g);
    ck_coat_describe(&c->coat, words, sizeof(words));
    ck_genome_code(s->genome, code);
    ck_px bright = {236, 226, 210, 255}, dim = {150, 142, 136, 255};
    (void)snprintf(b, sizeof(b), "%s, %s", s->name, words);
    ck_room_text(r, 3, 1, b, bright);
    ck_room_text(r, 3, 2, code, dim);
    int col = 3;
    for (int l = CK_LOCUS_O; l <= CK_LOCUS_L; l++) {
        (void)snprintf(b, sizeof(b), "%s/%s", ck_allele_name((ck_locus)l, g.a[l][0]),
                       l == CK_LOCUS_O && g.karyotype == CK_XY ? "Y" : ck_allele_name((ck_locus)l, g.a[l][1]));
        ck_room_text(r, col, 3, b, dim);
        col += (int)strlen(b) + 2;
    }
    const struct { const char* name; float v; } bars[] = {
        {"energy", c->mind.energy}, {"hunger", c->mind.hunger}, {"boredom", c->mind.boredom},
        {"lonely", c->mind.lonely}, {"trust", c->mind.trust}, {"strain", c->mind.strain}};
    for (int i = 0; i < 6; i++) {
        (void)snprintf(b, sizeof(b), "%-8s", bars[i].name);
        ck_room_text(r, 3, 5 + i, b, dim);
        for (int k = 0; k < 12; k++) ck_room_text(r, 12 + k, 5 + i, k < (int)(bars[i].v * 12.0f + 0.5f) ? "#" : ".", k < (int)(bars[i].v * 12.0f + 0.5f) ? bright : dim);
    }
}

/* Shells that are gone, and the one ckitty itself was started from. */
static void drop_dead(ck_shells* w) {
    ck_shell_drop(w, env_pid("CKITTY_SHELL"));
    for (int i = 0; i < CK_SESSIONS; i++) {
        uint32_t id = w->session[i].id;
        if (id && kill((pid_t)id, 0) != 0 && errno == ESRCH) ck_shell_drop(w, id);
    }
}

/* Writes the cat back. What the hooks wrote about shells is newer than what
 * this process remembers, so that part of the file stays. */
static void save_mine(ck_state* s, const ck_cat* cat) {
    int fd = state_open(1);
    ck_state now;
    if (fd < 0) return;
    if (state_load(fd, &now) && now.genome == s->genome) s->shells = now.shells;
    drop_dead(&s->shells);
    s->mind = cat->mind;
    s->mind.watched = 0.0f;
    s->mind.duty = 0;
    s->seen = now_s();
    (void)state_save(fd, s);
    close(fd);
}

static int live(ck_genome visit, int visiting, int show, ck_color_mode mode, int ascii, int quiet, int still) {
    ck_state s;
    int fresh = 0, keep = !visiting;
    if (visiting) new_state(&s, visit);
    else {
        int fd = state_open(1);
        if (fd < 0) { keep = 0; new_state(&s, chance_genome()); }
        else {
            if (!state_load(fd, &s)) {
                if (!state_empty(fd)) { close(fd); return fail("the state file is not a ckitty file; move it away or run ckitty --forget", NULL); }
                new_state(&s, chance_genome());
                fresh = 1;
            }
            int64_t away = now_s() - s.seen;
            ck_state_catch_up(&s, now_s(), utc_offset());
            ck_temper t;
            ck_temper_from_genome(s.genome, &t);
            drop_dead(&s.shells);
            if (away > 3 * 3600) ck_mind_note(&s.mind, &t, CK_NOTE_HELLO, 0, 0.0f);
            (void)state_save(fd, &s);
            close(fd);
        }
    }
    if (!screen_on()) return fail("this needs a terminal; try ckitty --once", NULL);

    static ck_cat cat;
    ck_cat_init(&cat, s.genome);
    cat.mind = s.mind;
    char path[1024] = "";
    (void)state_path(path, sizeof(path));
    struct stat st, seen;
    memset(&seen, 0, sizeof(seen));
    (void)stat(path, &seen);

    double last = clock_s(), saved_at = last, looked = last, touched = last;
    char in[512];
    size_t in_len = 0;
    int show_help = fresh, show_card = 0, placed = 0;
    int64_t now = now_s();
    int32_t zone = utc_offset();
    while (!quit_now) {
        if (resized) {
            resized = 0;
            struct winsize ws;
            int cols = 80, rows = 24;
            if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col && ws.ws_row) { cols = ws.ws_col; rows = ws.ws_row; }
            ck_room_layout(&room, cols, rows);
            emits("\x1b[0m\x1b[2J");
            shown_ok = 0;
            if (!placed) { ck_cat_place(&cat, &room.world, 0, (float)room.cols * 0.7f); ck_cat_settle(&cat, &room.world); placed = 1; }
            else if (cat.ledge >= room.world.ledges || cat.x > room.world.x1) ck_cat_place(&cat, &room.world, 0, (float)room.cols);
        }
        struct pollfd p = {STDIN_FILENO, POLLIN, 0};
        /* A sleeping cat needs few frames. */
        int calm = cat.signal == CK_QUIET && cat.mind.act == CK_SLEEP && cat.dest_ledge < 0 && !room.world.moth;
        (void)poll(&p, 1, still ? 500 : calm ? 160 : 33);
        if (p.revents & (POLLHUP | POLLERR)) break;
        double t = clock_s();
        float dt = (float)(t - last);
        last = t;
        if (p.revents & POLLIN) {
            ssize_t n = read(STDIN_FILENO, in + in_len, sizeof(in) - in_len);
            if (n == 0) break;
            if (n > 0) in_len += (size_t)n;
        }
        size_t used;
        size_t at = 0;
        ck_input e;
        /* A lone escape may be the start of a report that is still on its way. */
        int torn = (p.revents & POLLIN) && in_len > 0 && in[in_len - 1] == '\x1b';
        if (torn) in_len--;
        while ((used = ck_input_next(in + at, in_len - at, &e)) > 0) {
            at += used;
            if (e.mouse) {
                if (e.press && over_cat(&cat, e.x, e.y)) { ck_mind_note(&cat.mind, &cat.temper, CK_NOTE_PET, 0, 0.0f); touched = t; }
                room.moth.led = 1;
                room.moth.goal_x = (float)e.x * 2.0f + 1.0f;
                room.moth.goal_y = (float)e.y * 4.0f + 2.0f;
                if (!room.world.moth && cat.mind.act != CK_SLEEP) { room.world.moth = 1; room.moth.x = room.moth.goal_x; room.moth.y = 2.0f; }
                touched = t;
                continue;
            }
            switch (e.key) {
                case 'q': case 3: quit_now = 1; break;
                case 27: if (show_help || show_card) show_help = show_card = 0; else quit_now = 1; break;
                case ' ': case 'p': ck_mind_note(&cat.mind, &cat.temper, CK_NOTE_PET, 0, 0.0f); touched = t; break;
                case 'm': room.world.moth = !room.world.moth; room.moth.led = 0; touched = t; break;
                case 'c': show_card = !show_card; show_help = 0; break;
                case '?': show_help = !show_help; show_card = 0; break;
                case 'h': quiet = !quiet; break;
                default: break;
            }
        }
        memmove(in, in + at, in_len - at);
        in_len -= at;
        if (in_len == sizeof(in)) in_len = 0;
        if (torn) in[in_len++] = '\x1b';

        cat.mind.watched = t - touched < 40.0 ? 1.0f : 0.0f;
        int known = 0;
        cat.signal = (uint8_t)(show >= 0 ? (ck_signal)show : ck_shell_signal(&s.shells, now, NULL, &known, NULL));
        cat.mind.duty = known > 0 || show >= 0;
        if (t - looked > 0.3) {
            looked = t;
            now = now_s();
            zone = utc_offset();
            /* The hook writes the same file; when it has, that is the cat now. */
            if (keep && stat(path, &st) == 0 && (st.st_mtime != seen.st_mtime || st.st_size != seen.st_size || st.st_ino != seen.st_ino
#ifdef __APPLE__
                || st.st_mtimespec.tv_nsec != seen.st_mtimespec.tv_nsec
#else
                || st.st_mtim.tv_nsec != seen.st_mtim.tv_nsec
#endif
                )) {
                int fd = state_open(0);
                ck_state other;
                if (fd >= 0 && state_load(fd, &other) && other.genome == s.genome) { s = other; cat.mind = s.mind; drop_dead(&s.shells); saved_at = t; }
                if (fd >= 0) close(fd);
                seen = st;
            } else if (keep && t - saved_at > 20.0) {
                saved_at = t;
                save_mine(&s, &cat);
                (void)stat(path, &seen);
            }
            ck_mind_new_day(&cat.mind, ck_day_number(now, zone));
        }
        float hour = ck_hour(now, zone);
        if (still) {
            ck_mind_step(&cat.mind, &cat.temper, dt, hour);
            ck_cat_settle(&cat, &room.world);
            dt = 0.0f;
        }
        while (dt > 0.0f) {
            float d = dt > 0.05f ? 0.05f : dt;
            ck_room_step(&room, &cat, d, hour);
            dt -= d;
            if (dt > 2.0f) dt = 2.0f;
        }
        ck_room_draw(&room, &cat, &pic, hour, moon_phase(now), ascii);
        if (show_help) help(&room);
        if (show_card) card(&room, &s, &cat);
        if (!quiet && room.rows > 6) {
            char words[200];
            if (show >= 0) (void)snprintf(words, sizeof(words), "%s: %s %s.", ck_signal_name(show), s.name, ck_signal_move(show));
            else if (!ck_shell_words(&s.shells, now, words, sizeof(words))) ck_day_words(&cat.mind, s.name, hour, words, sizeof(words));
            ck_room_text(&room, 2, room.rows - 1, words, (ck_px){176, 166, 156, 255});
            if (room.cols > 100) ck_room_text(&room, room.cols - 8, room.rows - 1, "? keys", (ck_px){110, 104, 104, 255});
        }
        present(ascii ? CK_COLOR_NONE : mode);
    }
    screen_off();
    if (keep) save_mine(&s, &cat);
    return 0;
}

/* ---------- entry ---------- */

/* Loads your cat as it is now, without creating or writing anything. */
static int peek(ck_state* s) {
    int fd = state_open(0);
    int ok = fd >= 0 && state_load(fd, s);
    if (fd >= 0) close(fd);
    if (ok) ck_state_catch_up(s, now_s(), utc_offset());
    return ok;
}

/* --note start PID, wait PID, bye PID, commit, or STATUS [SECONDS [PID]]. */
static int do_note(int n, char** arg) {
    enum { START, WAIT, BYE, COMMIT, END } what = END;
    long status = 0;
    double seconds = 0.0;
    uint32_t pid = 0;
    char* end;
    if (!strcmp(arg[0], "start")) what = START;
    else if (!strcmp(arg[0], "wait")) what = WAIT;
    else if (!strcmp(arg[0], "bye")) what = BYE;
    else if (!strcmp(arg[0], "commit")) what = COMMIT;
    else {
        status = strtol(arg[0], &end, 10);
        if (*end || end == arg[0] || status < 0 || status > 255) return fail("not an exit status", arg[0]);
        if (n > 1) {
            seconds = strtod(arg[1], &end);
            if (*end || end == arg[1] || !(seconds >= 0.0)) return fail("not a number of seconds", arg[1]);
        }
    }
    if (what != COMMIT) {
        const char* text = what == END ? (n > 2 ? arg[2] : NULL) : n > 1 ? arg[1] : NULL;
        pid = parse_pid(text);
        if (!pid && (text || what != END)) return fail("not a process number", text);
    }
    int fd = state_open(1);
    if (fd < 0) return 1;
    ck_state s;
    if (!state_load(fd, &s)) {
        if (!state_empty(fd)) { close(fd); return 1; }
        new_state(&s, chance_genome());
    }
    int64_t now = now_s();
    ck_state_catch_up(&s, now, utc_offset());
    ck_temper t;
    ck_temper_from_genome(s.genome, &t);
    /* The shell this one was started from is only waiting for it. */
    uint32_t shell = env_pid("CKITTY_SHELL"), outer = pid == shell ? env_pid("CKITTY_OUTER") : shell;
    if (pid && outer) ck_shell_drop(&s.shells, outer);
    int real = 1;
    if (what == START) ck_shell_start(&s.shells, pid, now);
    else if (what == WAIT) ck_shell_ask(&s.shells, pid, now);
    else if (what == BYE) ck_shell_drop(&s.shells, pid);
    else if (what == END && pid) real = ck_shell_end(&s.shells, pid, now, (int)status, (float)(seconds > 1e6 ? 1e6 : seconds));
    if (what == COMMIT) ck_mind_note(&s.mind, &t, CK_NOTE_COMMIT, 0, 0.0f);
    else if (what == END && real) ck_mind_note(&s.mind, &t, CK_NOTE_EXIT, (int)status, (float)(seconds > 86400.0 ? 86400.0 : seconds));
    int ok = state_save(fd, &s);
    close(fd);
    return ok ? 0 : 1;
}

static int do_adopt(ck_genome genome) {
    char path[1024], old[1040];
    if (!state_path(path, sizeof(path))) return fail("no home directory to keep a cat in", NULL);
    (void)snprintf(old, sizeof(old), "%s.old", path);
    (void)rename(path, old);
    int fd = state_open(1);
    if (fd < 0) return fail("cannot write", path);
    ck_state s;
    new_state(&s, genome);
    int ok = state_save(fd, &s);
    close(fd);
    if (!ok) return fail("cannot write", path);
    char words[128];
    ck_coat c;
    ck_coat_from_genome(genome, &c);
    ck_coat_describe(&c, words, sizeof(words));
    printf("%s is yours now, a %s.\n", s.name, words);
    return 0;
}

int main(int argc, char** argv) {
    enum { LIVE, DAY, LINE, ONCE, CARD, DUMP } what = LIVE;
    int tty = isatty(STDOUT_FILENO), ascii = 0, quiet = 0, still = 0, show = -1, have_cat = 0, have_pose = 0;
    const char* wrap_open = "";
    const char* wrap_close = "";
    const char* pose = "sit";
    uint64_t frame = 0;
    ck_genome genome = 0;

    for (int i = 1; i < argc; i++) {
        const char* a = argv[i];
        const char* next = i + 1 < argc ? argv[i + 1] : NULL;
#define IS(x) (strcmp(a, x) == 0)
        if (IS("-h") || IS("--help")) { usage(stdout); return 0; }
        if (IS("-v") || IS("--version")) { puts("ckitty " VERSION); return 0; }
        if (IS("--hook")) {
            const char* text = !next ? NULL : !strcmp(next, "zsh") ? hook_zsh : !strcmp(next, "bash") ? hook_bash :
                               !strcmp(next, "fish") ? hook_fish : !strcmp(next, "git") ? hook_git :
                               !strcmp(next, "claude") ? hook_claude : NULL;
            if (!text) return fail("--hook takes zsh, bash, fish, git or claude", next);
            fputs(text, stdout);
            return 0;
        }
        if (IS("--note")) {
            if (!next) return fail("--note takes an exit status and seconds, or commit", NULL);
            return do_note(argc - i - 1, argv + i + 1);
        }
        if (IS("--adopt")) {
            if (!next || !parse_cat(next, &genome)) return fail("not a cat", next);
            return do_adopt(genome);
        }
        if (IS("--litter")) {
            unsigned long n = 1;
            if (i + 2 >= argc) return fail("--litter takes a queen and a tom", NULL);
            if (i + 3 < argc) {
                char* end;
                errno = 0;
                n = strtoul(argv[i + 3], &end, 10);
                if (*end || end == argv[i + 3] || errno || n > UINT32_MAX || argv[i + 3][0] == '-') return fail("not a litter number", argv[i + 3]);
            }
            return do_litter(argv[i + 1], argv[i + 2], (uint32_t)n);
        }
        if (IS("--name")) {
            if (!next || !ck_name_ok(next)) return fail("a name is 1 to 23 printable bytes", NULL);
            int fd = state_open(1);
            ck_state s;
            if (fd < 0) return fail("cannot open the state file", NULL);
            if (!state_load(fd, &s)) {
                if (!state_empty(fd)) { close(fd); return fail("the state file is not a ckitty file", NULL); }
                new_state(&s, chance_genome());
            }
            memcpy(s.name, next, strlen(next) + 1);
            int ok = state_save(fd, &s);
            close(fd);
            if (!ok) return fail("cannot write the state file", NULL);
            printf("%s it is.\n", s.name);
            return 0;
        }
        if (IS("--forget")) {
            char path[1024];
            if (!state_path(path, sizeof(path))) return 1;
            if (unlink(path) != 0 && errno != ENOENT) return fail("cannot delete", path);
            printf("Deleted %s\n", path);
            return 0;
        }
        if (IS("-s") || IS("--seed") || IS("--cat")) {
            if (!next || !parse_cat(next, &genome)) return fail("a cat is a seed from 0 to 4294967295 or a 13 character code", next);
            have_cat = 1; i++; continue;
        }
        if (IS("--card")) {
            what = CARD;
            if (next && next[0] != '-') {
                if (!parse_cat(next, &genome)) return fail("not a cat", next);
                have_cat = 1; i++;
            }
            continue;
        }
        if (IS("--line")) {
            what = LINE;
            if (next && !strcmp(next, "zsh")) { wrap_open = "%{"; wrap_close = "%}"; tty = 1; i++; }
            else if (next && !strcmp(next, "bash")) { wrap_open = "\001"; wrap_close = "\002"; tty = 1; i++; }
            continue;
        }
        if (IS("--day")) { what = DAY; continue; }
        if (IS("--once")) { what = ONCE; continue; }
        if (IS("--dump")) { what = DUMP; continue; }
        if (IS("--color")) { tty = 1; continue; }
        if (IS("-a") || IS("--ascii")) { ascii = 1; continue; }
        if (IS("--quiet")) { quiet = 1; continue; }
        if (IS("--still")) { still = 1; continue; }
        if (IS("--show")) {
            show = next ? ck_signal_parse(next) : -1;
            if (show < 0) return fail("--show takes quiet, working, stuck, failing or waiting", next);
            i++; continue;
        }
        if (IS("--frame")) {
            char* end;
            errno = 0;
            if (!next || next[0] == '-') return fail("--frame takes a number", next);
            frame = strtoull(next, &end, 10);
            if (*end || end == next || errno) return fail("--frame takes a number", next);
            i++; continue;
        }
        const char* p = a;
        if (IS("-p") || IS("--pose")) { if (!next) return fail("--pose takes sit, sleep, play or walk", NULL); p = next; i++; }
        if (!strcmp(p, "sit") || !strcmp(p, "sleep") || !strcmp(p, "play") || !strcmp(p, "walk")) {
            if (have_pose) return fail("one pose at a time", p);
            pose = p; have_pose = 1; continue;
        }
        return fail("I do not know", a);
#undef IS
    }

    ck_color_mode mode = ascii ? CK_COLOR_NONE : color_mode(tty);
    if (mode == CK_COLOR_NONE || !utf8_locale()) ascii = what != LINE;
    if (what == DUMP) return do_dump(have_cat ? genome : chance_genome(), pose, frame, mode, ascii);
    if (what == LIVE && isatty(STDIN_FILENO) && isatty(STDOUT_FILENO)) return live(genome, have_cat, show, mode, ascii, quiet, still);
    if (what == LIVE) return fail("this needs a terminal; try ckitty --once", NULL);

    ck_state s;
    if (have_cat) new_state(&s, genome);
    else if (!peek(&s)) {
        if (what == LINE) return 0;   /* no cat yet, so nothing in the prompt */
        puts("No cat yet. Run ckitty once and one will move in.");
        return 1;
    }
    char text[512];
    switch (what) {
        case DAY:
            ck_day_words(&s.mind, s.name, now_hour(), text, sizeof(text));
            puts(text);
            drop_dead(&s.shells);
            if (ck_shell_words(&s.shells, now_s(), text, sizeof(text))) puts(text);
            return 0;
        case LINE:
            ck_line(&s, mode, wrap_open, wrap_close, text, sizeof(text));
            fputs(text, stdout);
            return 0;
        case CARD: return do_card(&s, mode, ascii, !have_cat);
        default: {
            ck_cat cat;
            still_life(&cat, &s);
            draw_cat(&cat);
            print_pic(mode, ascii);
            return 0;
        }
    }
}

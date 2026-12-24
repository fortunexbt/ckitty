#include "ck.h"

#include <math.h>
#include <string.h>

/* What can be known about a shell from when commands start, when they stop and
 * how they exit. */

static int bucket(int64_t seconds) {
    if (seconds < 1) return 0;
    int b = 1 + (int)(2.0f * log2f((float)seconds));
    return b >= CK_BUCKETS ? CK_BUCKETS - 1 : b;
}

static ck_session* find(ck_shells* w, uint32_t id, int64_t now) {
    ck_session* free_slot = NULL;
    ck_session* oldest = &w->session[0];
    if (!id) id = 1;
    for (int i = 0; i < CK_SESSIONS; i++) {
        ck_session* s = &w->session[i];
        if (s->id == id) return s;
        if (!s->id && !free_slot) free_slot = s;
        int64_t a = s->start > s->end ? s->start : s->end, b = oldest->start > oldest->end ? oldest->start : oldest->end;
        if (a < b) oldest = s;
    }
    ck_session* s = free_slot ? free_slot : oldest;
    memset(s, 0, sizeof(*s));
    s->id = id;
    s->end = now;
    return s;
}

void ck_shell_start(ck_shells* w, uint32_t id, int64_t now) {
    ck_session* s = find(w, id, now);
    s->start = now;
    s->asked = 0;
}

int ck_shell_end(ck_shells* w, uint32_t id, int64_t now, int status, float seconds) {
    ck_session* s = NULL;
    for (int i = 0; i < CK_SESSIONS; i++) if (id && w->session[i].id == id && w->session[i].start > 0) s = &w->session[i];
    if (!s) return 0;
    if (!(seconds >= 0.0f)) seconds = 0.0f;
    if (seconds > 1e6f) seconds = 1e6f;
    s->start = 0;
    s->end = now;
    s->took = (uint32_t)seconds;
    s->asked = 0;
    int stopped = status == 130 || status == 146 || status == 148;
    if (status == 0) s->streak = 0;
    else if (!stopped && status != 127) s->streak++;
    /* A command you gave up on says nothing about how long it would take. */
    if (stopped) return 1;
    uint32_t total = 0;
    for (int i = 0; i < CK_BUCKETS; i++) total += w->took[i];
    if (total >= 4000) for (int i = 0; i < CK_BUCKETS; i++) w->took[i] /= 2;
    w->took[bucket((int64_t)seconds)]++;
    return 1;
}

void ck_shell_ask(ck_shells* w, uint32_t id, int64_t now) {
    ck_session* s = find(w, id, now);
    s->start = 0;
    s->end = now;
    s->asked = 1;
}

void ck_shell_drop(ck_shells* w, uint32_t id) {
    for (int i = 0; i < CK_SESSIONS; i++) if (w->session[i].id == id) memset(&w->session[i], 0, sizeof(ck_session));
}

static uint32_t lasted(const ck_shells* w, int64_t seconds) {
    uint32_t n = 0;
    for (int i = bucket(seconds); i < CK_BUCKETS; i++) n += w->took[i];
    return n;
}

int ck_unusual(const ck_shells* w, int64_t t) {
    if (t < 45) return 0;
    if (t >= 4 * 3600) return 1;
    uint32_t total = lasted(w, 0);
    if (total < 20) return t >= 15 * 60;
    /* Of the commands that got a third of the way here, how many got here? */
    float reached = (float)lasted(w, t / 3), past = (float)lasted(w, t);
    if (reached >= 8.0f) return (past + 0.5f) / (reached + 1.0f) < 0.06f;
    /* Hardly anything ever ran this long: wait for clear daylight between
     * this one and all the others. */
    return lasted(w, (int64_t)((float)t / 2.5f)) == 0 && t >= 90;
}

ck_signal ck_session_signal(const ck_shells* w, const ck_session* s, int64_t now) {
    if (!s->id) return CK_QUIET;
    if (s->start > 0) {
        int64_t t = now - s->start;
        if (t < 3 || t > 24 * 3600) return CK_QUIET;
        return ck_unusual(w, t) ? CK_STUCK : CK_WORKING;
    }
    int64_t idle = now - s->end;
    if (idle < 0) idle = 0;
    if (s->asked) return idle < 8 * 3600 ? CK_WAITING : CK_QUIET;
    if (s->streak >= 2 && idle < 10 * 60) return CK_FAILING;
    /* Something long finished and nobody has come back to that prompt. */
    if (s->took >= 30 && idle >= 6 && idle < 30 * 60) return CK_WAITING;
    return CK_QUIET;
}

ck_signal ck_shell_signal(const ck_shells* w, int64_t now, int* count, int* known, int64_t* since) {
    ck_signal top = CK_QUIET;
    int n = 0, all = 0;
    int64_t from = now;
    for (int i = 0; i < CK_SESSIONS; i++) {
        const ck_session* s = &w->session[i];
        if (!s->id) continue;
        all++;
        ck_signal g = ck_session_signal(w, s, now);
        if (g < top || g == CK_QUIET) continue;
        int64_t at = s->start > 0 ? s->start : s->end;
        if (g > top) { top = g; n = 0; from = at; }
        n++;
        if (at < from) from = at;
    }
    if (count) *count = n;
    if (known) *known = all;
    if (since) *since = from;
    return top;
}

const char* ck_signal_name(int signal) {
    static const char* const names[CK_SIGNALS] = {"quiet", "working", "stuck", "failing", "waiting"};
    return signal >= 0 && signal < CK_SIGNALS ? names[signal] : "";
}

int ck_signal_parse(const char* name) {
    for (int i = 0; i < CK_SIGNALS; i++) if (strcmp(name, ck_signal_name(i)) == 0) return i;
    return -1;
}

const char* ck_signal_move(int signal) {
    static const char* const names[CK_SIGNALS] = {
        "keeps to itself", "runs from side to side", "chases its tail, close up", "jumps on the spot", "comes to the glass and pats it"};
    return signal >= 0 && signal < CK_SIGNALS ? names[signal] : "";
}

typedef struct { char* p; size_t cap, len; } Text;

static void add(Text* t, const char* s) {
    while (*s && t->len + 1 < t->cap) t->p[t->len++] = *s++;
    if (t->cap) t->p[t->len] = '\0';
}

static void add_n(Text* t, int64_t n) {
    char b[24];
    int at = 23;
    b[at] = '\0';
    if (n < 0) n = 0;
    do { b[--at] = (char)('0' + n % 10); n /= 10; } while (n && at > 0);
    add(t, &b[at]);
}

static void span(Text* t, int64_t s) {
    if (s < 0) s = 0;
    int64_t n = s < 90 ? s : s < 5400 ? (s + 30) / 60 : (s + 1800) / 3600;
    add_n(t, n);
    add(t, s < 90 ? " second" : s < 5400 ? " minute" : " hour");
    if (n != 1) add(t, "s");
}

int ck_shell_words(const ck_shells* w, int64_t now, char* out, size_t cap) {
    Text t = {out, cap, 0};
    int n, known;
    int64_t since;
    if (cap) out[0] = '\0';
    ck_signal g = ck_shell_signal(w, now, &n, &known, &since);
    if (g == CK_QUIET) return 0;
    if (known > 1) { add_n(&t, n); add(&t, " of "); add_n(&t, known); add(&t, " shells "); add(&t, n == 1 ? "is " : "are "); }
    else add(&t, "Your shell is ");
    switch (g) {
        case CK_WORKING: add(&t, "working, "); span(&t, now - since); add(&t, " so far."); break;
        case CK_STUCK: add(&t, "at "); span(&t, now - since); add(&t, ", longer than your commands usually take."); break;
        case CK_FAILING: add(&t, "failing over and over."); break;
        default: add(&t, "waiting for you, "); span(&t, now - since); add(&t, " now."); break;
    }
    return (int)t.len;
}

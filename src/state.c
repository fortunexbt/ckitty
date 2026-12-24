#include "ck.h"

#include <math.h>
#include <string.h>

/* The whole memory of a cat is one short text file, `key value` per line.
 * You can read it, and so can you decide whether it says too much. */

static const char magic[] = "ckitty 2\n";

typedef struct { char* p; size_t len; int full; } Out;

static void put(Out* o, const char* s, size_t n) {
    if (o->len + n >= CK_STATE_MAX) { o->full = 1; return; }
    memcpy(o->p + o->len, s, n);
    o->len += n;
    o->p[o->len] = '\0';
}

static void put_int(Out* o, const char* key, int64_t value) {
    char b[24];
    int at = 24;
    uint64_t u = value < 0 ? (uint64_t)0 - (uint64_t)value : (uint64_t)value;
    b[--at] = '\n';
    do { b[--at] = (char)('0' + u % 10U); u /= 10U; } while (u);
    if (value < 0) b[--at] = '-';
    put(o, key, strlen(key));
    put(o, " ", 1);
    put(o, &b[at], (size_t)(24 - at));
}

static void put_row(Out* o, const char* key, const int64_t* v, int n) {
    put(o, key, strlen(key));
    for (int i = 0; i < n; i++) {
        char b[24];
        int at = 24;
        uint64_t u = v[i] < 0 ? 0U : (uint64_t)v[i];
        do { b[--at] = (char)('0' + u % 10U); u /= 10U; } while (u);
        put(o, " ", 1);
        put(o, &b[at], (size_t)(24 - at));
    }
    put(o, "\n", 1);
}

typedef struct { const char* key; size_t at; float scale, max; } Real;
typedef struct { const char* key; size_t at; } Count;

static const Real reals[] = {
    {"energy", offsetof(ck_mind, energy), 1000.0f, 1.0f}, {"hunger", offsetof(ck_mind, hunger), 1000.0f, 1.0f},
    {"boredom", offsetof(ck_mind, boredom), 1000.0f, 1.0f}, {"lonely", offsetof(ck_mind, lonely), 1000.0f, 1.0f},
    {"itch", offsetof(ck_mind, itch), 1000.0f, 1.0f}, {"trust", offsetof(ck_mind, trust), 100000.0f, 1.0f},
    {"nerves", offsetof(ck_mind, nerves), 1000.0f, 1.0f}, {"strain", offsetof(ck_mind, strain), 1000.0f, 1.0f},
    {"relief", offsetof(ck_mind, relief), 1000.0f, 1.0f},
    {"act-for", offsetof(ck_mind, act_time), 1.0f, 86400.0f}, {"act-least", offsetof(ck_mind, act_min), 1.0f, 86400.0f}};

static const Count counts[] = {
    {"ok", offsetof(ck_mind, tally.ok)}, {"failed", offsetof(ck_mind, tally.failed)},
    {"commits", offsetof(ck_mind, tally.commits)}, {"pets", offsetof(ck_mind, tally.pets)},
    {"waits", offsetof(ck_mind, tally.waits)}, {"streak", offsetof(ck_mind, tally.streak)},
    {"longest", offsetof(ck_mind, tally.longest)}};

#define LEN(a) (sizeof(a) / sizeof((a)[0]))

int ck_name_ok(const char* name) {
    size_t n = 0;
    for (; name[n]; n++) {
        unsigned char c = (unsigned char)name[n];
        if (c < 32 || c == 127 || n >= 23) return 0;
    }
    return n > 0;
}

int ck_state_write(const ck_state* s, char out[CK_STATE_MAX]) {
    Out o = {out, 0, 0};
    char code[CK_CODE_LEN + 1];
    ck_genome_code(s->genome, code);
    put(&o, magic, sizeof(magic) - 1);
    put(&o, "cat ", 4); put(&o, code, CK_CODE_LEN); put(&o, "\n", 1);
    put(&o, "name ", 5); put(&o, s->name, strlen(s->name)); put(&o, "\n", 1);
    put_int(&o, "born", s->born);
    put_int(&o, "seen", s->seen);
    put_int(&o, "act", s->mind.act);
    for (size_t i = 0; i < LEN(reals); i++) {
        float v;
        memcpy(&v, (const char*)&s->mind + reals[i].at, sizeof(v));
        if (!(v >= 0.0f)) v = 0.0f;
        if (v > reals[i].max) v = reals[i].max;
        put_int(&o, reals[i].key, (int64_t)(v * reals[i].scale + 0.5f));
    }
    put_int(&o, "dice", (int64_t)(s->mind.rng.s >> 1));
    put_int(&o, "day", s->mind.tally.day);
    for (size_t i = 0; i < LEN(counts); i++) {
        uint32_t v;
        memcpy(&v, (const char*)&s->mind + counts[i].at, sizeof(v));
        put_int(&o, counts[i].key, (int64_t)v);
    }
    /* One line per shell: id, running since, ended at, took, streak, asked. */
    for (int i = 0; i < CK_SESSIONS; i++) {
        const ck_session* e = &s->shells.session[i];
        if (!e->id) continue;
        int64_t v[6] = {e->id, e->start, e->end, e->took, e->streak, e->asked};
        put_row(&o, "shell", v, 6);
    }
    int64_t took[CK_BUCKETS];
    for (int i = 0; i < CK_BUCKETS; i++) took[i] = s->shells.took[i];
    put_row(&o, "took", took, CK_BUCKETS);
    return o.full ? 0 : (int)o.len;
}

static int parse_int(const char* p, size_t n, int64_t* out) {
    int neg = n && *p == '-';
    if (neg) { p++; n--; }
    if (n == 0 || n > 19) return 0;
    uint64_t v = 0;
    for (size_t i = 0; i < n; i++) {
        if (p[i] < '0' || p[i] > '9') return 0;
        v = v * 10U + (uint64_t)(p[i] - '0');
    }
    if (v > (uint64_t)INT64_MAX) return 0;
    *out = neg ? -(int64_t)v : (int64_t)v;
    return 1;
}

/* Up to max numbers separated by spaces; -1 when anything else is in there. */
static int parse_row(const char* p, size_t n, int64_t* out, int max) {
    int k = 0;
    size_t at = 0;
    while (at < n) {
        size_t end = at;
        while (end < n && p[end] != ' ') end++;
        if (k >= max || !parse_int(p + at, end - at, &out[k]) || out[k] < 0) return -1;
        k++;
        at = end + 1;
    }
    return k;
}

static uint32_t small(int64_t v, uint32_t max) { return v < 0 ? 0U : v > (int64_t)max ? max : (uint32_t)v; }

static int is(const char* key, const char* p, size_t n) { return strlen(key) == n && memcmp(key, p, n) == 0; }

int ck_state_read(ck_state* s, const char* text, size_t len) {
    size_t head = sizeof(magic) - 1;
    if (len < head || len >= CK_STATE_MAX || memcmp(text, magic, head) != 0) return 0;
    memset(s, 0, sizeof(*s));
    size_t at = head;
    int have_cat = 0, shells = 0;
    ck_mind_init(&s->mind, 0);
    while (at < len) {
        size_t end = at;
        while (end < len && text[end] != '\n') end++;
        size_t sp = at;
        while (sp < end && text[sp] != ' ') sp++;
        const char* key = text + at;
        size_t kn = sp - at;
        const char* val = sp < end ? text + sp + 1 : text + end;
        size_t vn = sp < end ? end - sp - 1 : 0;
        at = end + 1;
        int64_t v;
        if (is("cat", key, kn)) {
            if (vn != CK_CODE_LEN || !ck_genome_parse(val, vn, &s->genome)) return 0;
            have_cat = 1;
        } else if (is("name", key, kn)) {
            if (vn < sizeof(s->name)) {
                memcpy(s->name, val, vn);
                s->name[vn] = '\0';
                if (memchr(s->name, '\0', vn) || !ck_name_ok(s->name)) s->name[0] = '\0';
            }
        } else if (is("shell", key, kn)) {
            int64_t r[6];
            if (shells < CK_SESSIONS && parse_row(val, vn, r, 6) == 6 && r[0] > 0 && r[0] <= UINT32_MAX) {
                ck_session* e = &s->shells.session[shells++];
                e->id = (uint32_t)r[0];
                e->start = r[1]; e->end = r[2];
                e->took = small(r[3], 10000000U); e->streak = small(r[4], 1000000U); e->asked = r[5] > 0;
            }
        } else if (is("took", key, kn)) {
            int64_t r[CK_BUCKETS];
            if (parse_row(val, vn, r, CK_BUCKETS) == CK_BUCKETS)
                for (int i = 0; i < CK_BUCKETS; i++) s->shells.took[i] = small(r[i], 1000000U);
        } else if (parse_int(val, vn, &v)) {
            if (is("born", key, kn)) s->born = v;
            else if (is("seen", key, kn)) s->seen = v;
            else if (is("act", key, kn)) s->mind.act = (uint8_t)(v >= 0 && v < CK_ACTS ? v : CK_WATCH);
            else if (is("dice", key, kn)) s->mind.rng.s = (uint64_t)v << 1;
            else if (is("day", key, kn)) s->mind.tally.day = v >= -1 && v < INT32_MAX ? (int32_t)v : -1;
            else {
                for (size_t i = 0; i < LEN(reals); i++) {
                    if (!is(reals[i].key, key, kn)) continue;
                    float f = v < 0 ? 0.0f : (float)v / reals[i].scale;
                    if (f > reals[i].max) f = reals[i].max;
                    memcpy((char*)&s->mind + reals[i].at, &f, sizeof(f));
                }
                for (size_t i = 0; i < LEN(counts); i++) {
                    if (!is(counts[i].key, key, kn)) continue;
                    uint32_t u = v < 0 ? 0U : v > UINT32_MAX - 1 ? UINT32_MAX - 1 : (uint32_t)v;
                    memcpy((char*)&s->mind + counts[i].at, &u, sizeof(u));
                }
            }
        }
    }
    if (!have_cat) return 0;
    if (!s->name[0]) {
        const char* name = ck_cat_name(s->genome);
        memcpy(s->name, name, strlen(name) + 1);
    }
    return 1;
}

float ck_hour(int64_t now, int32_t utc_offset) {
    int64_t s = (now % 86400 + utc_offset) % 86400;
    if (s < 0) s += 86400;
    return (float)s / 3600.0f;
}

int32_t ck_day_number(int64_t now, int32_t utc_offset) {
    int64_t s = now / 86400 * 86400;
    s = (now - s) + utc_offset - 4 * 3600;
    int64_t day = now / 86400 + (s < 0 ? -1 : s / 86400);
    return day < 0 || day > INT32_MAX ? 0 : (int32_t)day;
}

void ck_state_catch_up(ck_state* s, int64_t now, int32_t utc_offset) {
    ck_temper t;
    ck_temper_from_genome(s->genome, &t);
    /* A clock that jumped, or a file from long ago: a week is enough living
     * to forget where it started. */
    if (now < 0) now = 0;
    if (s->seen > now || s->seen < 0) s->seen = now;
    if (now - s->seen > 7 * 86400) s->seen = now - 7 * 86400;
    s->mind.watched = 0.0f;
    while (now - s->seen >= 60) {
        ck_mind_step(&s->mind, &t, 60.0f, ck_hour(s->seen, utc_offset));
        s->seen += 60;
    }
    if (now > s->seen) {
        ck_mind_step(&s->mind, &t, (float)(now - s->seen), ck_hour(now, utc_offset));
        s->seen = now;
    }
    ck_mind_new_day(&s->mind, ck_day_number(now, utc_offset));
}

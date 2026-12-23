#include "ck.h"

#include <math.h>
#include <string.h>

/* Drives rise and fall on their own clocks. Each act is worth something for
 * the drives as they stand, and the cat does whatever is worth most, for a
 * while. Sleep follows two processes: pressure that builds while awake, and a
 * clock with a peak at dawn and another at dusk. */

#define HOUR 3600.0f
#define MINUTE 60.0f

static float clamp01(float x) { return x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x; }

static float bump(float hour, float centre, float width) {
    float d = fabsf(hour - centre);
    if (d > 12.0f) d = 24.0f - d;
    return expf(-(d * d) / (2.0f * width * width));
}

float ck_alertness(float hour) {
    return 0.30f + 0.70f * bump(hour, 6.5f, 1.5f) + 0.70f * bump(hour, 19.0f, 2.0f) + 0.10f * bump(hour, 12.5f, 1.5f);
}

void ck_temper_from_genome(ck_genome genome, ck_temper* out) {
    ck_rng r = {ck_mix(genome ^ UINT64_C(0x74656d706572))};
    out->play = 0.8f + 0.4f * ck_randf(&r);
    out->appetite = 0.85f + 0.3f * ck_randf(&r);
    out->nap = 0.92f + 0.16f * ck_randf(&r);
    out->nerve = 0.7f + 0.6f * ck_randf(&r);
    out->affection = 0.8f + 0.4f * ck_randf(&r);
}

void ck_mind_init(ck_mind* m, ck_genome genome) {
    memset(m, 0, sizeof(*m));
    m->rng.s = ck_mix(genome ^ UINT64_C(0x6d696e64));
    m->energy = 0.8f; m->hunger = 0.2f; m->boredom = 0.4f;
    m->lonely = 0.3f; m->itch = 0.3f; m->trust = 0.3f;
    m->act = CK_WATCH;
    m->act_min = 60.0f;
    m->tally.day = -1;
}

void ck_mind_new_day(ck_mind* m, int32_t day) {
    if (m->tally.day == day) return;
    memset(&m->tally, 0, sizeof(m->tally));
    m->tally.day = day;
}

const char* ck_act_name(int act) {
    static const char* const names[CK_ACTS] = {
        "asleep", "loafing", "watching", "washing", "eating", "wandering", "hunting", "running laps",
        "kneading", "sitting with you", "pushing things off", "bringing you something", "stretching"};
    return act >= 0 && act < CK_ACTS ? names[act] : "";
}

static float between(ck_mind* m, float a, float b) { return a + (b - a) * ck_randf(&m->rng); }

static float act_length(ck_mind* m, ck_act act) {
    float s;
    switch (act) {
        case CK_SLEEP: return between(m, 25.0f, 80.0f) * MINUTE;
        case CK_LOAF: s = between(m, 5.0f, 18.0f) * MINUTE; break;
        case CK_WATCH: s = between(m, 3.0f, 12.0f) * MINUTE; break;
        case CK_GROOM: s = between(m, 3.0f, 8.0f) * MINUTE; break;
        case CK_EAT: s = between(m, 2.0f, 4.0f) * MINUTE; break;
        case CK_ROAM: s = between(m, 2.0f, 6.0f) * MINUTE; break;
        case CK_PLAY: s = between(m, 2.0f, 7.0f) * MINUTE; break;
        case CK_COMPANY: s = between(m, 6.0f, 18.0f) * MINUTE; break;
        case CK_KNEAD: s = between(m, 1.0f, 4.0f) * MINUTE; break;
        case CK_ZOOM: return between(m, 7.0f, 12.0f);
        case CK_KNOCK: return between(m, 12.0f, 16.0f);
        case CK_GIFT: return 14.0f;
        case CK_STRETCH: return 3.4f;
        default: return MINUTE;
    }
    /* Being watched makes a cat do things sooner. */
    return s * (1.0f - 0.955f * m->watched);
}

void ck_mind_do(ck_mind* m, ck_act act, float seconds) {
    m->act = (uint8_t)act;
    m->act_time = 0.0f;
    m->act_min = seconds > 0.0f ? seconds : act_length(m, act);
}

static void reflex(ck_mind* m, ck_reflex r) {
    m->reflex = (uint8_t)r;
    m->reflex_time = 0.0f;
}

static void choose(ck_mind* m, const ck_temper* t, float hour) {
    float alert = ck_alertness(hour);
    float tired = 1.0f - m->energy;
    float u[CK_ACTS] = {0.0f};

    u[CK_SLEEP] = 1.42f * tired * t->nap * (1.38f - alert) * (1.0f - 0.7f * m->nerves) * (1.0f - 0.55f * m->watched);
    if (m->act == CK_SLEEP) u[CK_SLEEP] *= 1.35f;       /* staying asleep is easy */
    u[CK_LOAF] = 0.30f + 0.18f * tired;
    u[CK_WATCH] = 0.25f + 0.12f * alert + 0.25f * m->nerves;
    u[CK_GROOM] = 0.98f * powf(m->itch, 1.4f);
    u[CK_EAT] = m->hunger > 0.35f ? 1.25f * m->hunger * m->hunger * t->appetite : 0.0f;
    u[CK_ROAM] = 0.62f * m->boredom * (0.45f + alert);
    if (m->energy > 0.3f) u[CK_PLAY] = 0.95f * powf(m->boredom, 1.3f) * (0.3f + alert) * t->play;
    if (m->energy > 0.55f) u[CK_ZOOM] = 1.25f * m->energy * m->boredom * alert * t->play;
    /* Trouble draws a cat that trusts you, and not one that does not. */
    u[CK_COMPANY] = (0.70f * m->lonely + 1.15f * m->strain) * (0.35f + 0.85f * m->trust) * t->affection;
    u[CK_KNOCK] = 0.95f * m->boredom * m->lonely * (0.3f + alert) * t->play;
    if (m->duty) u[CK_PLAY] = u[CK_ZOOM] = 0.0f;
    if (m->act == CK_COMPANY) u[CK_KNEAD] = 0.45f + 0.75f * m->trust + 0.3f * m->strain;

    if (m->act != CK_SLEEP) u[m->act] *= 0.72f;          /* had enough of this */
    int best = CK_LOAF;
    float top = -1.0f;
    for (int i = 0; i < CK_ACTS; i++) {
        if (u[i] <= 0.0f) continue;
        float v = u[i] + 0.13f * (ck_randf(&m->rng) - 0.5f);
        if (v > top) { top = v; best = i; }
    }
    if (m->act == CK_SLEEP && best != CK_SLEEP) best = CK_STRETCH;
    ck_mind_do(m, (ck_act)best, 0.0f);
}

static float toward(float x, float goal, float dt, float tau) { return goal + (x - goal) * expf(-dt / tau); }

void ck_mind_step(ck_mind* m, const ck_temper* t, float dt, float hour) {
    if (dt <= 0.0f) return;
    int asleep = m->act == CK_SLEEP;
    /* An audience speeds up everything but sleep. */
    float fast = 1.0f + 24.0f * m->watched;
    float d = dt * fast;

    if (asleep) {
        m->energy = toward(m->energy, 1.0f, dt, 1.35f * HOUR);
    } else {
        static const float effort[CK_ACTS] = {0.0f, 0.8f, 1.0f, 1.0f, 1.0f, 1.8f, 4.0f, 9.0f, 1.0f, 0.8f, 1.5f, 1.5f, 1.0f};
        m->energy = toward(m->energy, 0.0f, dt * (1.0f + 3.0f * m->watched), 2.1f * HOUR / effort[m->act]);
    }
    m->hunger = clamp01(m->hunger + (m->act == CK_EAT ? -d / (3.0f * MINUTE) : dt / ((asleep ? 5.0f : 2.4f) * HOUR) * t->appetite));
    m->itch = clamp01(m->itch + (m->act == CK_GROOM ? -d / (7.0f * MINUTE) : d / ((asleep ? 9.0f : 1.6f) * HOUR)));
    float bored = asleep ? d / (4.0f * HOUR) : d / (1.1f * HOUR);
    if (m->act == CK_PLAY || m->act == CK_KNOCK) bored = -d / (5.0f * MINUTE);
    if (m->act == CK_ZOOM) bored = -dt / 14.0f;
    if (m->act == CK_ROAM || m->act == CK_GIFT) bored = -d / (14.0f * MINUTE);
    m->boredom = clamp01(m->boredom + bored);
    float near = m->act == CK_COMPANY || m->act == CK_KNEAD;
    m->lonely = clamp01(m->lonely + (near > 0.0f ? -d / (16.0f * MINUTE) : dt / (5.0f * HOUR) * t->affection * (1.0f + 6.0f * m->watched)));
    /* Trust drifts back to wary over a week or so. */
    m->trust = toward(m->trust, 0.25f, dt, 200.0f * HOUR);
    m->nerves = toward(m->nerves, 0.0f, dt, 5.0f * MINUTE);
    m->strain = toward(m->strain, 0.0f, dt, 40.0f * MINUTE);
    m->relief = toward(m->relief, 0.0f, dt, 10.0f * MINUTE);
    m->pet_heat = toward(m->pet_heat, 0.0f, dt, 20.0f);
    m->reflex_time += dt;
    if (m->reflex != CK_CALM && m->reflex_time > (m->reflex == CK_PURR ? 3.5f : 1.8f)) m->reflex = CK_CALM;

    m->act_time += dt;
    int done = m->act_time >= m->act_min;
    if (asleep && m->energy > 0.94f && m->act_time > 10.0f * MINUTE) done = 1;
    if (m->act == CK_EAT && m->hunger <= 0.0f) done = 1;
    if (m->act == CK_GROOM && m->itch <= 0.0f) done = 1;
    if (done) choose(m, t, hour);
}

void ck_mind_note(ck_mind* m, const ck_temper* t, ck_note note, int status, float seconds) {
    if (!(seconds >= 0.0f)) seconds = 0.0f;
    if (seconds > 86400.0f) seconds = 86400.0f;
    int asleep = m->act == CK_SLEEP;
    ck_tally* y = &m->tally;

    if (note == CK_NOTE_PET) {
        y->pets++;
        m->pet_heat = clamp01(m->pet_heat + 0.12f);
        if (m->pet_heat > 0.82f + 0.15f * m->trust) {
            /* Every cat has a number of strokes after which it is over. */
            m->trust = clamp01(m->trust - 0.015f);
            m->nerves = clamp01(m->nerves + 0.3f);
            reflex(m, CK_ANNOYED);
            if (!asleep) ck_mind_do(m, CK_ROAM, 0.0f);
            return;
        }
        m->trust = clamp01(m->trust + 0.012f * (1.0f - m->trust) * t->affection);
        m->lonely = clamp01(m->lonely - 0.12f);
        m->strain = clamp01(m->strain - 0.04f);
        reflex(m, CK_PURR);
        return;
    }
    if (note == CK_NOTE_HELLO) {
        if (asleep && m->energy < 0.35f) { reflex(m, CK_EAR); return; }
        reflex(m, CK_CHIRP);
        ck_mind_do(m, asleep ? CK_STRETCH : CK_COMPANY, 0.0f);
        return;
    }
    if (note == CK_NOTE_COMMIT) {
        y->commits++;
        m->relief = clamp01(m->relief + 0.4f);
        m->strain *= 0.7f;
        reflex(m, CK_CHIRP);
        ck_mind_do(m, CK_GIFT, 0.0f);
        return;
    }

    /* Ctrl-C and Ctrl-Z are your decision, not a failure. */
    if (status == 130 || status == 146 || status == 148) return;
    if (seconds > (float)y->longest) y->longest = (uint32_t)seconds;
    int waited = seconds >= 30.0f;
    if (waited) y->waits++;

    if (status == 0) {
        uint32_t streak = y->streak;
        y->ok++;
        y->streak = 0;
        if (streak >= 2) {
            m->relief = 1.0f;
            m->strain *= 0.45f;
            m->boredom = clamp01(m->boredom + 0.3f);
            reflex(m, CK_CHIRP);
            ck_mind_do(m, m->duty ? CK_STRETCH : CK_ZOOM, 0.0f);
        } else if (waited) {
            m->relief = clamp01(m->relief + 0.4f);
            reflex(m, CK_CHIRP);
            ck_mind_do(m, asleep ? CK_STRETCH : CK_COMPANY, 0.0f);
        } else {
            reflex(m, asleep ? CK_CALM : CK_EAR);
        }
        return;
    }
    y->failed++;
    y->streak++;
    float weight = status == 127 ? 0.08f : 0.16f;
    weight += 0.05f * (seconds > 240.0f ? 4.0f : seconds / 60.0f);
    m->strain = clamp01(m->strain + (1.0f - m->strain) * weight);
    m->nerves = clamp01(m->nerves + 0.22f * t->nerve);
    int crash = status == 132 || status == 134 || status == 136 || status == 138 || status == 139;
    if (crash) {
        m->nerves = clamp01(m->nerves + 0.5f);
        reflex(m, CK_STARTLE);
        ck_mind_do(m, CK_WATCH, 0.0f);
    } else {
        reflex(m, asleep ? CK_EAR : CK_GLANCE);
        if (y->streak >= 3 && m->act != CK_COMPANY && m->act != CK_KNEAD) ck_mind_do(m, CK_COMPANY, 0.0f);
    }
}

/* ---------- words ---------- */

typedef struct { char* p; size_t cap, len; } Text;

static void add(Text* t, const char* s) {
    while (*s && t->len + 1 < t->cap) t->p[t->len++] = *s++;
    if (t->cap) t->p[t->len] = '\0';
}

static void number(Text* t, uint32_t n, int capital) {
    static const char* const small[] = {"no", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine", "ten"};
    char b[12];
    int at = 11;
    if (n <= 10) {
        size_t start = t->len;
        add(t, small[n]);
        if (capital && t->len > start && t->p[start] >= 'a') t->p[start] = (char)(t->p[start] - 32);
        return;
    }
    b[at] = '\0';
    while (n && at > 0) { b[--at] = (char)('0' + n % 10U); n /= 10U; }
    add(t, &b[at]);
}

static void count(Text* t, uint32_t n, const char* one, const char* many, int capital) {
    number(t, n, capital);
    add(t, " ");
    add(t, n == 1 ? one : many);
}

static void span(Text* t, uint32_t seconds) {
    if (seconds < 90) { count(t, seconds, "second", "seconds", 0); return; }
    if (seconds < 5400) { count(t, (seconds + 30) / 60, "minute", "minutes", 0); return; }
    count(t, (seconds + 1800) / 3600, "hour", "hours", 0);
}

int ck_day_words(const ck_mind* m, const char* name, float hour, char* out, size_t cap) {
    Text t = {out, cap, 0};
    if (cap) out[0] = '\0';
    const ck_tally* y = &m->tally;
    uint32_t runs = y->ok + y->failed;
    int late = hour < 4.0f;

    if (y->streak >= 3) {
        count(&t, y->streak, "failure", "failures in a row", 1);
        add(&t, ". ");
    } else if (m->relief > 0.55f && y->failed && y->streak == 0) {
        add(&t, "It works again. ");
    } else if (y->commits || y->failed) {
        if (y->commits) count(&t, y->commits, "commit", "commits", 1);
        if (y->commits && y->failed) add(&t, ", ");
        if (y->failed) count(&t, y->failed, "failure", "failures", !y->commits);
        add(&t, " today. ");
    } else if (runs) {
        count(&t, runs, "command", "commands", 1);
        add(&t, " and nothing broke. ");
    } else {
        add(&t, "Quiet so far. ");
    }
    if (late && runs) { add(&t, "It is late. "); }

    add(&t, name);
    switch (m->act) {
        case CK_SLEEP:
            add(&t, " has been asleep for ");
            span(&t, (uint32_t)(m->act_time < 0.0f ? 0.0f : m->act_time));
            break;
        case CK_COMPANY: add(&t, m->strain > 0.3f ? " has come to sit with you" : " wants some company"); break;
        case CK_ZOOM: add(&t, " is running laps"); break;
        case CK_GIFT: add(&t, " has brought you a moth"); break;
        case CK_KNOCK: add(&t, " is about to push something off"); break;
        default:
            add(&t, " is ");
            add(&t, ck_act_name(m->act));
    }
    add(&t, ".");
    return (int)t.len;
}

void ck_day_run(ck_genome genome, uint32_t salt, const ck_event* events, int n,
                uint8_t acts[1440], uint8_t reflexes[1440], uint8_t strain[1440]) {
    ck_mind m;
    ck_temper t;
    ck_temper_from_genome(genome, &t);
    ck_mind_init(&m, genome);
    m.rng.s ^= ck_mix(salt);
    m.trust = 0.6f;
    /* Two days of living first, so the day does not begin from the defaults. */
    for (int i = 0; i < 2880; i++) ck_mind_step(&m, &t, MINUTE, fmodf(4.0f + (float)i / 60.0f, 24.0f));
    ck_mind_new_day(&m, 0);
    for (int i = 0; i < 1440; i++) {
        uint8_t seen = CK_CALM;
        for (int e = 0; e < n; e++) {
            if (events[e].minute != i) continue;
            ck_mind_note(&m, &t, (ck_note)events[e].note, events[e].status, (float)events[e].seconds);
            seen = m.reflex;
        }
        acts[i] = m.act;
        reflexes[i] = seen;
        strain[i] = (uint8_t)(m.strain * 255.0f);
        ck_mind_step(&m, &t, MINUTE, fmodf(4.0f + (float)i / 60.0f, 24.0f));
    }
}

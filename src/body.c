#include "ck.h"

#include <math.h>
#include <string.h>

/* The body carries out what the mind decides: where to go, how to get there,
 * and what each act looks like. Every pose parameter chases its goal on a
 * spring, so a change of mind halfway through a movement still looks like a
 * cat. */

#define PI 3.14159265f
#define GRAVITY 430.0f

static float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static float smooth(float t) { t = clampf(t, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }
static float rnd(ck_cat* c, float a, float b) { return a + (b - a) * ck_randf(&c->rng); }

void ck_cat_init(ck_cat* c, ck_genome genome) {
    memset(c, 0, sizeof(*c));
    ck_coat_from_genome(genome, &c->coat);
    ck_temper_from_genome(c->coat.genome, &c->temper);
    ck_mind_init(&c->mind, c->coat.genome);
    c->rng.s = ck_mix(c->coat.genome ^ UINT64_C(0x626f6479));
    ck_pose_get(CK_POSE_SIT, &c->goal);
    c->now = c->goal;
    c->heading = c->heading_goal = 0.9f;
    c->age = 1.0f;
    c->dest_ledge = -1;
    c->shown_act = CK_ACTS;
    c->thing = -1;
    c->next_blink = 2.0f;
    c->next_twitch = 4.0f;
}

static float inside(const ck_world* w, int ledge, float x) {
    const ck_ledge* l = &w->ledge[ledge];
    float pad = 7.0f;
    if (l->x1 - l->x0 < 2.0f * pad) return 0.5f * (l->x0 + l->x1);
    return clampf(x, l->x0 + pad, l->x1 - pad);
}

int ck_ledge_below(const ck_world* w, float x, float y) {
    int best = -1;
    for (int i = 0; i < w->ledges; i++) {
        const ck_ledge* l = &w->ledge[i];
        if (x < l->x0 - 2.0f || x > l->x1 + 2.0f || l->y < y - 1.0f) continue;
        if (best < 0 || l->y < w->ledge[best].y) best = i;
    }
    return best;
}

void ck_cat_place(ck_cat* c, const ck_world* w, int ledge, float x) {
    if (w->ledges <= 0) return;
    ledge = ledge < 0 || ledge >= w->ledges ? 0 : ledge;
    c->ledge = ledge;
    c->x = inside(w, ledge, x);
    c->y = w->ledge[ledge].y;
    c->vx = c->vy = 0.0f;
    c->motion = CK_ON_GROUND;
    c->dest_ledge = -1;
}

void ck_cat_go(ck_cat* c, const ck_world* w, int ledge, float x, float pace) {
    if (ledge < 0 || ledge >= w->ledges) return;
    c->dest_ledge = ledge;
    c->dest_x = inside(w, ledge, x);
    c->pace = pace;
}

/* A ledge the cat can see, preferring ones with the given flag. */
static int pick_ledge(ck_cat* c, const ck_world* w, int flag, int want_other) {
    int best = -1;
    float score = -1e9f;
    for (int i = 0; i < w->ledges; i++) {
        const ck_ledge* l = &w->ledge[i];
        if (l->x1 < w->x0 + 8.0f || l->x0 > w->x1 - 8.0f || l->y < w->y0 + 34.0f || l->y > w->y1 + 1.0f) continue;
        float s = rnd(c, 0.0f, 30.0f) - 0.10f * fabsf(l->y - c->y);
        if (flag && (l->flags & flag)) s += 1000.0f;
        if (want_other && i == c->ledge) s -= 40.0f;
        if (l->x1 - l->x0 < 14.0f) s -= 60.0f;
        if (s > score) { score = s; best = i; }
    }
    return best < 0 ? c->ledge : best;
}

static float visible_x(ck_cat* c, const ck_world* w, int ledge) {
    const ck_ledge* l = &w->ledge[ledge];
    float a = l->x0 > w->x0 + 16.0f ? l->x0 : w->x0 + 16.0f, b = l->x1 < w->x1 - 16.0f ? l->x1 : w->x1 - 16.0f;
    return b <= a ? 0.5f * (l->x0 + l->x1) : rnd(c, a, b);
}

/* ---------- getting about ---------- */

static void face(ck_cat* c, float dx, float turn) {
    if (fabsf(dx) < 0.5f) return;
    c->heading_goal = dx > 0.0f ? turn : PI - turn;
}

static void gather(ck_cat* c, const ck_world* w, int ledge, float x) {
    c->motion = CK_GATHER;
    c->motion_time = 0.0f;
    c->land_ledge = ledge;
    c->land_x = inside(w, ledge, x);
    c->vx = 0.0f;
    face(c, c->land_x - c->x, 0.25f);
}

static void take_off(ck_cat* c, const ck_world* w) {
    float y1 = w->ledge[c->land_ledge].y;
    float dx = c->land_x - c->x;
    float top = (y1 < c->y ? y1 : c->y) - 7.0f - 0.10f * fabsf(dx);
    float up = sqrtf(2.0f * GRAVITY * (c->y - top));
    float t = up / GRAVITY + sqrtf(2.0f * (y1 - top) / GRAVITY);
    c->vy = -up;
    c->vx = dx / t;
    c->air_time = t;
    c->motion = CK_IN_AIR;
    c->motion_time = 0.0f;
}

/* Travel toward dest; returns 1 once there. */
static int travel(ck_cat* c, const ck_world* w, float dt) {
    if (c->dest_ledge >= w->ledges) c->dest_ledge = -1;
    if (c->ledge >= w->ledges) c->ledge = w->ledges - 1;

    if (c->motion == CK_GATHER) {
        if (c->motion_time > (c->pace > 60.0f ? 0.14f : 0.30f)) take_off(c, w);
        return 0;
    }
    if (c->motion == CK_IN_AIR) {
        c->vy += GRAVITY * dt;
        c->x += c->vx * dt;
        c->y += c->vy * dt;
        if (c->land_ledge >= w->ledges) c->land_ledge = w->ledges - 1;
        if (c->motion_time >= c->air_time || (c->vy > 0.0f && c->y >= w->ledge[c->land_ledge].y)) {
            c->ledge = c->land_ledge;
            c->y = w->ledge[c->ledge].y;
            c->x = inside(w, c->ledge, c->x);
            c->motion = CK_ABSORB;
            c->motion_time = 0.0f;
            c->event = CK_EV_LANDED;
            c->event_index = c->ledge;
        }
        return 0;
    }
    if (c->motion == CK_ABSORB) {
        c->vx *= expf(-dt * 12.0f);
        if (c->motion_time > (c->pace > 60.0f ? 0.10f : 0.22f)) c->motion = CK_ON_GROUND;
        return 0;
    }

    c->y = w->ledge[c->ledge].y;
    if (c->dest_ledge < 0) { c->vx = 0.0f; return 1; }
    float target = c->dest_x;
    if (c->dest_ledge != c->ledge) {
        /* Walk to the spot nearest the landing, then jump. */
        const ck_ledge* to = &w->ledge[c->dest_ledge];
        float land = clampf(c->x, to->x0 + 9.0f, to->x1 - 9.0f);
        if (to->x1 - to->x0 < 18.0f) land = 0.5f * (to->x0 + to->x1);
        target = inside(w, c->ledge, land);
        if (fabsf(target - c->x) < 1.0f || fabsf(land - c->x) < 30.0f) {
            float run = clampf(c->dest_x - land, -22.0f, 22.0f);
            gather(c, w, c->dest_ledge, land + run);
            return 0;
        }
    }
    float dx = target - c->x;
    float reach = fabsf(dx);
    if (reach < 0.6f) {
        c->x = target;
        c->vx = 0.0f;
        if (c->dest_ledge == c->ledge) { c->dest_ledge = -1; return 1; }
        return 0;
    }
    face(c, dx, c->pace > 60.0f ? 0.12f : 0.25f);
    /* Turn first, then go; slow down in time to stop. */
    float turned = cosf(c->heading) * (dx > 0.0f ? 1.0f : -1.0f);
    float want = c->pace * clampf(turned * 1.6f, 0.0f, 1.0f);
    float brake = sqrtf(2.0f * 260.0f * reach) + 4.0f;
    if (want > brake) want = brake;
    want *= dx > 0.0f ? 1.0f : -1.0f;
    c->vx += clampf(want - c->vx, -320.0f * dt, 320.0f * dt);
    float move = c->vx * dt;
    if (fabsf(move) > reach) move = dx;
    c->x += move;
    return 0;
}

/* Feet for the current speed. Stride length grows with speed, and the phase
 * follows distance covered, so a planted paw stays where it was put. */
static void gait(ck_cat* c, float dt) {
    static const float walk[4] = {0.25f, 0.75f, 0.0f, 0.5f};
    static const float trot[4] = {0.0f, 0.5f, 0.5f, 0.0f};
    static const float run[4] = {0.52f, 0.62f, 0.0f, 0.10f};
    float v = fabsf(c->vx);
    int kind = v < 34.0f ? 0 : v < 78.0f ? 1 : 2;
    const float* offset = kind == 0 ? walk : kind == 1 ? trot : run;
    float length = kind == 0 ? 17.0f : kind == 1 ? 27.0f : 62.0f;
    float duty = kind == 0 ? 0.64f : kind == 1 ? 0.48f : 0.27f;
    float lift = kind == 0 ? 2.6f : kind == 1 ? 3.6f : 6.0f;
    c->stride += v * dt / length;
    c->stride -= floorf(c->stride);
    float* g = c->goal.v;
    for (int i = 0; i < 4; i++) {
        float p = c->stride + offset[i];
        p -= floorf(p);
        float half = 0.5f * length * duty;
        if (half > 10.5f) half = 10.5f;
        float x, y = 0.0f;
        if (p < duty) x = half - 2.0f * half * (p / duty);
        else {
            float q = (p - duty) / (1.0f - duty);
            x = -half + 2.0f * half * smooth(q);
            y = lift * sinf(q * PI);
        }
        int at = P_FL_X + i * 3;
        g[at] = (i < 2 ? 8.6f : -9.6f) + x;
        g[at + 1] = y;
    }
    float beat = c->stride * 2.0f * PI;
    if (kind == 2) {
        float flex = sinf(beat);
        g[P_CHEST_X] = 9.0f + 2.2f * flex;
        g[P_HIP_X] = -9.0f - 1.6f * flex;
        g[P_ARCH] = 1.0f - 3.2f * flex;
        g[P_CHEST_Y] = 15.6f + 2.0f * sinf(beat + 0.8f);
        g[P_HIP_Y] = 16.2f + 2.0f * sinf(beat + 2.6f);
        g[P_HEAD_X] = 18.0f; g[P_HEAD_Y] = 22.5f; g[P_YAW] = 0.55f;
        g[P_TAIL_UP] = 0.2f; g[P_TAIL_CURL] = 0.5f; g[P_TAIL_HOOK] = 0.2f;
        g[P_EAR_L] = g[P_EAR_R] = -0.55f; g[P_PUPIL] = 0.9f;
    } else {
        g[P_CHEST_Y] = 16.7f + 0.35f * sinf(2.0f * beat);
        g[P_HIP_Y] = 16.9f + 0.35f * sinf(2.0f * beat + 1.6f);
        g[P_HEAD_Y] = 24.8f + 0.4f * sinf(2.0f * beat + 0.6f);
        g[P_HEAD_X] = 16.6f;
        g[P_TAIL_YAW] = 0.25f * sinf(beat);
        g[P_TAIL_HOOK] = -1.5f + 0.3f * sinf(beat + 1.0f);
    }
}

/* ---------- looking ---------- */

static void look_at(ck_cat* c, float x, float y, float eager) {
    float* g = c->goal.v;
    float hx = c->x + g[P_HEAD_X] * cosf(c->heading), hy = c->y - g[P_HEAD_Y];
    float dx = x - hx, dy = y - hy;
    float want = PI * 0.5f - clampf(dx / 46.0f, -1.0f, 1.0f) * 1.0f;
    float side = cosf(c->heading) < 0.0f ? -1.0f : 1.0f;
    g[P_YAW] = clampf((want - c->heading) * side, -0.55f, 1.65f);
    g[P_PITCH] = clampf(-dy / 60.0f, -0.62f, 0.62f) * eager;
    g[P_GAZE_X] = clampf(dx / 24.0f, -1.0f, 1.0f);
    g[P_GAZE_Y] = clampf(-dy / 24.0f, -1.0f, 1.0f);
}

/* Faces the person at the screen. */
static void look_out(ck_cat* c) {
    float side = cosf(c->heading) < 0.0f ? -1.0f : 1.0f;
    c->goal.v[P_YAW] = clampf((PI * 0.5f - c->heading) * side, -0.55f, 1.6f);
    c->goal.v[P_PITCH] = 0.04f;
    c->goal.v[P_GAZE_X] = c->goal.v[P_GAZE_Y] = 0.0f;
}

/* ---------- the acts ---------- */

static void base(ck_cat* c, ck_pose_id id) { ck_pose_get(id, &c->goal); }

static void turn_to(ck_cat* c, float toward_viewer) {
    c->heading_goal = cosf(c->heading_goal) >= 0.0f ? toward_viewer : PI - toward_viewer;
}

static void act_begin(ck_cat* c, const ck_world* w) {
    int act = c->mind.act;
    c->shown_act = (uint8_t)act;
    c->beat = 0.0f;
    c->phase = 0;
    c->count = 0;
    c->thing = -1;
    c->carrying = act == CK_GIFT;
    if (w->ledges <= 0) return;
    int l;
    switch (act) {
        case CK_SLEEP:
            l = pick_ledge(c, w, CK_COZY, 0);
            ck_cat_go(c, w, l, 0.5f * (w->ledge[l].x0 + w->ledge[l].x1) + rnd(c, -8.0f, 8.0f), 20.0f);
            break;
        case CK_EAT:
            l = pick_ledge(c, w, CK_BOWL, 0);
            ck_cat_go(c, w, l, w->ledge[l].x1 - 30.0f, 26.0f);
            break;
        case CK_WATCH:
            if (ck_randn(&c->rng, 2)) { l = pick_ledge(c, w, CK_VIEW, 0); ck_cat_go(c, w, l, visible_x(c, w, l), 22.0f); }
            break;
        case CK_COMPANY: case CK_GIFT:
            l = pick_ledge(c, w, CK_HOME, 0);
            ck_cat_go(c, w, l, visible_x(c, w, l), act == CK_GIFT ? 40.0f : 26.0f);
            break;
        case CK_ROAM:
            l = pick_ledge(c, w, 0, 1);
            ck_cat_go(c, w, l, visible_x(c, w, l), 23.0f);
            break;
        case CK_ZOOM:
            l = pick_ledge(c, w, 0, 1);
            ck_cat_go(c, w, l, visible_x(c, w, l), 135.0f);
            break;
        case CK_KNOCK:
            for (int i = 0; i < w->things; i++) {
                const ck_thing* t = &w->thing[i];
                if (!t->there || t->ledge < 0 || t->ledge >= w->ledges || t->y < w->y0 + 30.0f || t->y > w->y1) continue;
                if (c->thing < 0 || ck_randn(&c->rng, 2)) c->thing = i;
            }
            if (c->thing >= 0) {
                const ck_thing* t = &w->thing[c->thing];
                float mid = 0.5f * (w->ledge[t->ledge].x0 + w->ledge[t->ledge].x1);
                ck_cat_go(c, w, t->ledge, t->x + (t->x > mid ? -14.0f : 14.0f), 26.0f);
            }
            break;
        default: break;
    }
}

static void perform(ck_cat* c, const ck_world* w, float dt) {
    float* g = c->goal.v;
    float t = c->beat;
    float slow = c->clock;
    switch (c->mind.act) {
        case CK_SLEEP: {
            base(c, CK_POSE_CURL);
            turn_to(c, 0.12f);
            g[P_GIRTH] += 0.022f * sinf(slow * 2.0f);
            if (c->twitch > 0.0f) g[P_EAR_R] = -0.8f;
            break;
        }
        case CK_LOAF:
            base(c, CK_POSE_LOAF);
            turn_to(c, 0.45f);
            g[P_GIRTH] += 0.012f * sinf(slow * 1.7f);
            g[P_LID] = 0.55f + 0.25f * sinf(slow * 0.21f);
            break;
        case CK_GROOM: {
            base(c, CK_POSE_SIT);
            turn_to(c, 0.85f);
            float cycle = fmodf(t, 6.4f);
            if (cycle < 3.6f) {
                float lick = sinf(cycle * 2.0f * PI * 1.7f);
                g[P_FR_X] = 9.6f; g[P_FR_Y] = 17.6f + 0.5f * lick; g[P_FR_Z] = 1.6f;
                g[P_HEAD_X] = 7.2f; g[P_HEAD_Y] = 26.6f + 0.7f * lick;
                g[P_PITCH] = -0.42f + 0.10f * lick; g[P_LID] = 0.25f;
                g[P_MOUTH] = lick > 0.0f ? 0.22f : 0.0f;
            } else {
                float wipe = sinf((cycle - 3.6f) * 2.0f * PI * 1.05f);
                g[P_FR_X] = 9.0f; g[P_FR_Y] = 24.0f + 5.0f * wipe; g[P_FR_Z] = 4.6f;
                g[P_PITCH] = -0.30f; g[P_TILT] = -0.30f - 0.08f * wipe; g[P_LID] = 0.0f;
                g[P_EAR_R] = -0.55f - 0.35f * wipe;
            }
            break;
        }
        case CK_EAT:
            base(c, CK_POSE_CROUCH);
            c->heading_goal = 0.35f;
            g[P_CHEST_Y] = 10.6f; g[P_HIP_Y] = 13.0f;
            g[P_HEAD_X] = 17.5f; g[P_HEAD_Y] = 10.4f + 0.6f * sinf(t * 11.0f);
            g[P_PITCH] = -0.75f; g[P_LID] = 0.35f; g[P_PUPIL] = 0.4f; g[P_EAR_L] = g[P_EAR_R] = 0.1f;
            break;
        case CK_STRETCH: {
            base(c, CK_POSE_STRETCH);
            turn_to(c, 0.2f);
            float yawn = smooth((t - 0.5f) / 0.5f) * smooth((2.5f - t) / 0.5f);
            g[P_MOUTH] = yawn;
            g[P_PITCH] = 0.10f + 0.40f * yawn;
            if (t > 2.6f) base(c, CK_POSE_STAND);
            break;
        }
        case CK_KNEAD: {
            base(c, CK_POSE_LOAF);
            turn_to(c, 0.55f);
            float a = sinf(t * 2.0f * PI * 0.85f);
            g[P_CHEST_Y] = 12.0f + 0.25f * a; g[P_HEAD_Y] = 21.6f; g[P_HEAD_X] = 11.4f;
            g[P_FL_X] = 11.5f + 1.2f * a; g[P_FL_Y] = a > 0.0f ? 2.8f * a : 0.0f;
            g[P_FR_X] = 11.5f - 1.2f * a; g[P_FR_Y] = a < 0.0f ? -2.8f * a : 0.0f;
            g[P_TILT] = 0.05f * a; g[P_LID] = 0.12f + 0.12f * (sinf(slow * 0.6f) > 0.6f);
            look_out(c);
            g[P_PITCH] = 0.12f;
            break;
        }
        case CK_COMPANY: {
            base(c, CK_POSE_SIT);
            turn_to(c, 1.15f);
            look_out(c);
            /* The slow blink cats give people they like. */
            float s = fmodf(t, 6.0f);
            g[P_LID] = 1.0f - 0.95f * smooth((s - 3.0f) / 0.7f) * smooth((5.0f - s) / 0.6f);
            g[P_TILT] = 0.16f * sinf(t * 0.5f);
            break;
        }
        case CK_GIFT:
            base(c, CK_POSE_SIT);
            turn_to(c, 0.95f);
            if (t < 0.7f) { g[P_PITCH] = -0.6f; g[P_HEAD_Y] = 25.0f; g[P_HEAD_X] = 9.5f; }
            else {
                if (c->carrying) { c->carrying = 0; c->event = CK_EV_DROPPED; }
                look_out(c);
                g[P_PITCH] = t < 2.2f ? 0.1f : -0.25f * (sinf(t * 1.6f) > 0.3f);
            }
            break;
        case CK_ROAM:
            base(c, CK_POSE_STAND);
            g[P_YAW] = 0.9f + 0.5f * sinf(t * 2.1f);
            if (t > 1.6f && w->ledges > 0) {
                int l = pick_ledge(c, w, 0, ck_randn(&c->rng, 2));
                ck_cat_go(c, w, l, visible_x(c, w, l), rnd(c, 19.0f, 30.0f));
                c->beat = 0.0f;
            }
            break;
        case CK_ZOOM:
            if (w->ledges > 0) {
                int l = pick_ledge(c, w, 0, 1);
                float far = c->x > 0.5f * (w->x0 + w->x1) ? w->x0 + 20.0f : w->x1 - 20.0f;
                ck_cat_go(c, w, l, far, rnd(c, 120.0f, 150.0f));
            }
            break;
        case CK_KNOCK: {
            if (c->thing < 0 || c->thing >= w->things || (!w->thing[c->thing].there && c->phase == 0)) {
                base(c, CK_POSE_SIT);
                turn_to(c, 0.9f);
                break;
            }
            const ck_thing* th = &w->thing[c->thing];
            base(c, CK_POSE_SIT);
            c->heading_goal = th->x > c->x ? 0.42f : PI - 0.42f;
            look_at(c, th->x, c->y - 2.0f, 1.0f);
            float reach = 0.0f;
            if (t < 1.0f) reach = 0.0f;
            else if (t < 1.5f) reach = 0.45f * sinf((t - 1.0f) * 2.0f * PI);
            else if (t < 2.1f) reach = 0.6f * fabsf(sinf((t - 1.5f) * PI / 0.6f));
            else if (t < 3.4f) { reach = 0.25f; look_out(c); }       /* eye contact */
            else if (t < 4.0f) reach = 1.0f;
            if (reach > 0.02f) {
                g[P_FR_X] = 7.0f + 9.0f * reach; g[P_FR_Y] = 5.0f + 2.0f * sinf(reach * PI); g[P_FR_Z] = 1.5f;
                g[P_CHEST_X] = 3.2f + 1.6f * reach;
            }
            if (t >= 3.55f && c->phase == 0) {
                c->phase = 1;
                c->event = CK_EV_PUSHED;
                c->event_index = c->thing;
            }
            if (t > 3.7f && t < 6.0f) { g[P_PITCH] = -0.62f; g[P_HEAD_X] = 9.5f; g[P_HEAD_Y] = 26.0f; }
            if (t > 6.0f) look_out(c);
            break;
        }
        case CK_PLAY: {
            if (!w->moth) {
                base(c, CK_POSE_SIT);
                turn_to(c, 0.8f);
                g[P_YAW] = 0.5f + 0.7f * sinf(slow * 0.9f);
                g[P_PITCH] = 0.25f;
                break;
            }
            float dx = w->moth_x - c->x, dy = w->moth_y - (c->y - 14.0f);
            if (c->phase == 0) {
                /* Stalk: low, slow, stop when it might be seen. */
                base(c, CK_POSE_CROUCH);
                face(c, dx, 0.25f);
                look_at(c, w->moth_x, w->moth_y, 1.0f);
                float gap = fabsf(dx);
                if (gap > 46.0f && t > 0.35f) {
                    int l = ck_ledge_below(w, w->moth_x, w->moth_y + 6.0f);
                    if (l < 0) l = c->ledge;
                    float stop = w->moth_x - (dx > 0.0f ? 34.0f : -34.0f);
                    ck_cat_go(c, w, l, stop, gap > 120.0f ? 62.0f : 24.0f);
                    if (fabsf(inside(w, l, stop) - c->x) < 3.0f && l == c->ledge) { c->dest_ledge = -1; if (t > 1.0f) c->phase = 1; }
                    c->beat = c->dest_ledge < 0 ? t : 0.0f;
                } else if (t > 0.9f) { c->phase = 1; c->beat = 0.0f; }
            } else if (c->phase == 1) {
                base(c, CK_POSE_CROUCH);
                look_at(c, w->moth_x, w->moth_y, 1.0f);
                float wig = sinf(t * 2.0f * PI * 3.6f) * smooth(t / 0.3f);
                g[P_HIP_Z] = 1.5f * wig; g[P_HIP_Y] = 13.4f + 0.5f * fabsf(wig); g[P_HL_Y] = wig > 0.4f ? 0.8f : 0.0f; g[P_HR_Y] = wig < -0.4f ? 0.8f : 0.0f;
                g[P_TAIL_YAW] = 0.5f * wig;
                if (t > 1.05f) {
                    float far = clampf(dx, -62.0f, 62.0f);
                    int l = ck_ledge_below(w, c->x + far, (w->moth_y < c->y ? w->moth_y : c->y) + 4.0f);
                    if (l < 0) l = c->ledge;
                    c->phase = 2;
                    c->beat = 0.0f;
                    c->pace = 100.0f;
                    gather(c, w, l, c->x + far);
                    c->motion_time = 0.10f;
                    take_off(c, w);
                    /* Aim the arc at the moth rather than the landing. */
                    float rise = clampf(-dy, 6.0f, 60.0f);
                    float up = sqrtf(2.0f * GRAVITY * rise);
                    if (up > -c->vy) {
                        float top = c->y - rise;
                        c->vy = -up;
                        c->air_time = up / GRAVITY + sqrtf(2.0f * clampf(w->ledge[c->land_ledge].y - top, 0.0f, 1e6f) / GRAVITY);
                        c->vx = (c->land_x - c->x) / c->air_time;
                    }
                }
            } else {
                base(c, t < 0.5f ? CK_POSE_CROUCH : CK_POSE_SIT);
                look_at(c, w->moth_x, w->moth_y, 1.0f);
                if (t > 0.5f && fabsf(dx) < 34.0f && dy > -26.0f) {
                    /* Close enough to swat. */
                    float s = fmodf(t, 0.7f) / 0.7f;
                    g[P_FR_X] = 12.0f + 5.0f * sinf(s * PI); g[P_FR_Y] = 9.0f + 12.0f * (1.0f - s); g[P_FR_Z] = 2.0f;
                }
                if (t > 1.9f) { c->phase = 0; c->beat = 0.0f; }
            }
            break;
        }
        case CK_WATCH:
        default:
            base(c, CK_POSE_SIT);
            turn_to(c, 0.85f);
            if (w->moth) look_at(c, w->moth_x, w->moth_y, 1.0f);
            else {
                g[P_YAW] = 0.35f + 0.6f * sinf(slow * 0.35f) * sinf(slow * 0.13f + 1.0f);
                g[P_PITCH] = 0.06f * sinf(slow * 0.5f);
            }
            break;
    }
    (void)dt;
}

/* The five movements. Nothing here is subtle: still, across, round, up and
 * down, and close. */
static int report(ck_cat* c, const ck_world* w, float dt) {
    float* g = c->goal.v;
    int home = c->ledge;
    for (int i = 0; i < w->ledges; i++) if (w->ledge[i].flags & CK_HOME) { home = i; break; }
    const ck_ledge* l = &w->ledge[home];
    float mid = 0.5f * (l->x0 + l->x1);
    if (c->signal != c->shown_signal) {
        c->shown_signal = c->signal;
        c->beat = 0.0f;
        c->phase = 0;
        c->carrying = 0;
        c->dest_ledge = -1;
    }
    c->beat += dt;
    float t = c->beat;
    if (c->signal == CK_WORKING) {
        /* Laps at a run, end to end. */
        if (c->motion == CK_ON_GROUND && c->dest_ledge < 0) {
            c->phase = !c->phase;
            ck_cat_go(c, w, home, (c->x > mid) ? l->x0 : l->x1, 95.0f);
        }
        return 0;
    }
    if (c->ledge != home || (c->phase == 0 && fabsf(c->x - inside(w, home, mid)) > 3.0f)) {
        if (c->dest_ledge < 0) ck_cat_go(c, w, home, mid, 100.0f);
        return 0;
    }
    c->phase = 1;
    if (c->signal == CK_FAILING) {
        if (c->motion == CK_ON_GROUND) {
            base(c, CK_POSE_CROUCH);
            turn_to(c, 0.35f);
            if (c->motion_time > 0.14f) {
                c->land_ledge = home; c->land_x = c->x;
                c->vx = 0.0f; c->vy = -152.0f; c->air_time = 304.0f / GRAVITY;
                c->motion = CK_IN_AIR; c->motion_time = 0.0f;
            }
        }
        return c->motion == CK_ON_GROUND;
    }
    c->dest_ledge = -1;
    c->vx = 0.0f;
    if (c->signal == CK_STUCK) {
        /* Round and round after its own tail. */
        c->heading += dt * 7.4f;
        c->heading_goal = c->heading;
        c->heading_speed = 0.0f;
        c->vx = 40.0f;
        gait(c, dt);
        c->vx = 0.0f;
        g[P_CHEST_X] = 7.0f; g[P_HIP_X] = -7.0f; g[P_BEND] = -5.0f;
        g[P_HEAD_X] = 11.0f; g[P_HEAD_Y] = 20.0f; g[P_HEAD_Z] = 8.0f; g[P_YAW] = 1.5f;
        g[P_TAIL_UP] = 0.1f; g[P_TAIL_CURL] = 0.2f; g[P_TAIL_HOOK] = 0.0f; g[P_TAIL_YAW] = 0.7f; g[P_TAIL_SWEEP] = 1.3f;
        g[P_PUPIL] = 1.0f; g[P_LID] = 1.0f;
        return 1;
    }
    /* Waiting: right up at the front, patting the glass. */
    base(c, CK_POSE_SIT);
    c->heading_goal = PI * 0.5f - 0.12f;
    look_out(c);
    float pat = sinf(t * 2.0f * PI * 1.9f);
    g[P_FR_X] = 11.5f; g[P_FR_Y] = 21.0f + 6.0f * pat; g[P_FR_Z] = 8.5f;
    g[P_PUPIL] = 0.8f;
    g[P_MOUTH] = fmodf(t, 3.2f) < 0.5f ? 0.55f : 0.0f;
    g[P_TILT] = 0.10f * sinf(t * 1.3f);
    return 1;
}

static void reflexes(ck_cat* c) {
    float* g = c->goal.v;
    float t = c->mind.reflex_time;
    switch (c->mind.reflex) {
        case CK_EAR: g[P_EAR_R] = t < 0.12f || (t > 0.24f && t < 0.36f) ? -0.8f : 0.4f; break;
        case CK_GLANCE:
            if (c->motion != CK_ON_GROUND) break;
            look_out(c);
            g[P_EAR_L] = g[P_EAR_R] = -0.45f;
            g[P_PUPIL] = 0.75f;
            if (g[P_LID] < 0.9f) g[P_LID] = 0.9f;
            break;
        case CK_STARTLE:
            if (c->motion == CK_ON_GROUND && t < 1.6f) { base(c, CK_POSE_ARCH); c->heading_goal = cosf(c->heading_goal) > 0.0f ? 0.2f : PI - 0.2f; }
            break;
        case CK_CHIRP:
            if (t < 0.45f) g[P_MOUTH] = 0.45f;
            g[P_EAR_L] = g[P_EAR_R] = 0.4f;
            break;
        case CK_PURR:
            g[P_LID] = 0.0f;
            g[P_PITCH] += 0.22f;
            g[P_TILT] += 0.22f * sinf(t * 2.2f);
            g[P_EAR_L] = g[P_EAR_R] = -0.15f;
            break;
        case CK_ANNOYED:
            g[P_EAR_L] = g[P_EAR_R] = -0.9f;
            g[P_LID] = 0.6f;
            g[P_TAIL_YAW] += 0.9f * sinf(t * 16.0f);
            break;
        default: break;
    }
}

static float stiffness(int i) {
    if (i >= P_FL_X && i <= P_HR_Z) return 30.0f;
    if (i >= P_TAIL_UP && i <= P_TAIL_SWEEP) return i == P_TAIL_HOOK ? 5.0f : 7.5f;
    if (i == P_LID || i == P_MOUTH) return 38.0f;
    if (i == P_EAR_L || i == P_EAR_R) return 34.0f;
    if (i >= P_HEAD_X && i <= P_TILT) return 13.0f;
    if (i == P_GAZE_X || i == P_GAZE_Y) return 24.0f;
    return 14.0f;
}

static void springs(ck_cat* c, float dt) {
    int busy = c->motion != CK_ON_GROUND || fabsf(c->vx) > 1.0f;
    for (int i = 0; i < P_COUNT; i++) {
        float k = stiffness(i);
        if (busy && i >= P_FL_X && i <= P_HR_Z) k = 60.0f;
        if (busy && i <= P_PITCH) k *= 1.35f;
        /* Exact step of a critically damped spring, stable for any dt. */
        float x = c->now.v[i] - c->goal.v[i];
        float e = expf(-k * dt);
        float j = (c->speed.v[i] + k * x) * dt;
        c->now.v[i] = c->goal.v[i] + (x + j) * e;
        c->speed.v[i] = (c->speed.v[i] - k * j) * e;
    }
    float k = busy ? 13.0f : 8.0f;
    float x = c->heading - c->heading_goal, e = expf(-k * dt), j = (c->heading_speed + k * x) * dt;
    c->heading = c->heading_goal + (x + j) * e;
    c->heading_speed = (c->heading_speed - k * j) * e;
}

void ck_cat_step(ck_cat* c, const ck_world* w, float dt, float hour) {
    if (!(dt > 0.0f)) return;
    if (dt > 0.1f) dt = 0.1f;
    c->clock += dt;
    int was = c->mind.reflex;
    ck_mind_step(&c->mind, &c->temper, dt, hour);
    int signal = c->signal != CK_QUIET;
    if (!signal && c->shown_signal != CK_QUIET) {
        c->shown_signal = CK_QUIET;
        c->shown_act = CK_ACTS;
        c->heading -= 2.0f * PI * floorf(c->heading / (2.0f * PI));
        if (c->heading > PI) c->heading -= 2.0f * PI;
        c->heading_goal = c->heading < 0.0f ? 0.25f : c->heading;
    }
    if (!signal && c->mind.act != c->shown_act && c->motion == CK_ON_GROUND) act_begin(c, w);
    /* Walks up to the front only when it wants you. */
    float want = (c->signal == CK_WAITING || c->signal == CK_STUCK) && c->motion == CK_ON_GROUND && c->phase ? (c->signal == CK_STUCK ? 0.8f : 1.0f) : 0.0f;
    float nx = c->near - want, ne = expf(-5.0f * dt), nj = (c->near_speed + 5.0f * nx) * dt;
    c->near = want + (nx + nj) * ne;
    c->near_speed = (c->near_speed - 5.0f * nj) * ne;
    if (w->ledges <= 0) { springs(c, dt); return; }
    int posed = signal ? report(c, w, dt) : 0;

    if (c->mind.reflex == CK_CHIRP && was != CK_CHIRP) c->event = CK_EV_CHIRP;
    c->motion_time += dt;
    c->twitch -= dt;
    if (c->clock > c->next_twitch) { c->twitch = 0.16f; c->next_twitch = c->clock + rnd(c, 2.5f, 9.0f); }

    int there = travel(c, w, dt);
    if (signal && c->motion != CK_ON_GROUND) posed = 0;
    if (posed) {
        there = 1;
    } else if (there && signal) {
        base(c, CK_POSE_STAND);
    } else if (there) {
        c->beat += dt;
        perform(c, w, dt);
        reflexes(c);
    } else if (c->motion == CK_GATHER) {
        base(c, CK_POSE_CROUCH);
        c->goal.v[P_HIP_Y] = 11.0f;
        c->goal.v[P_PITCH] = 0.25f;
    } else if (c->motion == CK_IN_AIR) {
        base(c, c->motion_time < 0.55f * c->air_time ? CK_POSE_LEAP : CK_POSE_TUCK);
        c->goal.v[P_PITCH] = c->vy < 0.0f ? 0.2f : -0.3f;
    } else if (c->motion == CK_ABSORB) {
        base(c, CK_POSE_CROUCH);
        c->goal.v[P_CHEST_Y] = 9.0f;
    } else {
        base(c, CK_POSE_STAND);
        if (c->mind.act == CK_PLAY && c->pace < 30.0f) {
            /* Stalking keeps the belly down. */
            gait(c, dt);
            float* g = c->goal.v;
            g[P_CHEST_Y] -= 5.0f; g[P_HIP_Y] -= 4.0f; g[P_HEAD_Y] = 16.5f; g[P_HEAD_X] = 18.0f;
            g[P_TAIL_UP] = -0.2f; g[P_TAIL_CURL] = 0.7f; g[P_PUPIL] = 1.0f; g[P_EAR_L] = g[P_EAR_R] = 0.5f;
            if (w->moth) look_at(c, w->moth_x, w->moth_y, 1.0f);
        } else gait(c, dt);
        if (c->twitch > 0.0f) c->goal.v[P_EAR_L] = -0.6f;
    }

    if (c->clock > c->next_blink) { c->blink = 0.13f; c->next_blink = c->clock + rnd(c, 2.2f, 6.5f); }
    c->blink -= dt;
    if (c->blink > 0.0f) c->goal.v[P_LID] = 0.0f;
    if (there && !signal && c->mind.act != CK_SLEEP) {
        float lash = 0.10f + 0.5f * c->mind.nerves;
        c->goal.v[P_TAIL_YAW] += lash * sinf(c->clock * (1.1f + 4.0f * c->mind.nerves));
        c->goal.v[P_TAIL_HOOK] += 0.35f * sinf(c->clock * 0.9f + 1.0f);
        c->goal.v[P_CHEST_Y] += 0.18f * sinf(c->clock * 2.4f);
        if (c->twitch > 0.0f && c->mind.act != CK_GROOM) c->goal.v[P_EAR_L] = -0.7f;
    }
    springs(c, dt);

    /* The hop that goes with a fright. */
    if (!signal && c->mind.reflex == CK_STARTLE && was != CK_STARTLE && c->motion == CK_ON_GROUND) {
        c->land_ledge = c->ledge; c->land_x = c->x;
        c->vy = -70.0f; c->vx = 0.0f; c->air_time = 140.0f / GRAVITY;
        c->motion = CK_IN_AIR; c->motion_time = 0.0f;
        ck_pose_get(CK_POSE_ARCH, &c->now);
    }
}

void ck_cat_settle(ck_cat* c, const ck_world* w) {
    if (c->signal != CK_QUIET && w->ledges > 0) {
        /* One held pose per signal, for people who asked for no motion. */
        static const ck_pose_id held[CK_SIGNALS] = {CK_POSE_SIT, CK_POSE_STAND, CK_POSE_CROUCH, CK_POSE_ARCH, CK_POSE_SIT};
        int home = c->ledge;
        for (int i = 0; i < w->ledges; i++) if (w->ledge[i].flags & CK_HOME) { home = i; break; }
        ck_cat_place(c, w, home, 0.5f * (w->ledge[home].x0 + w->ledge[home].x1));
        base(c, held[c->signal]);
        c->now = c->goal;
        c->heading = c->heading_goal = c->signal == CK_WAITING ? 1.45f : 0.3f;
        c->near = c->signal == CK_WAITING ? 1.0f : 0.0f;
        memset(&c->speed, 0, sizeof(c->speed));
        return;
    }
    c->near = 0.0f;
    if (c->mind.act != c->shown_act) act_begin(c, w);
    if (w->ledges > 0 && c->dest_ledge >= 0 && c->dest_ledge < w->ledges) ck_cat_place(c, w, c->dest_ledge, c->dest_x);
    c->motion = CK_ON_GROUND;
    c->vx = 0.0f;
    perform(c, w, 0.0f);
    c->now = c->goal;
    c->heading = c->heading_goal;
    memset(&c->speed, 0, sizeof(c->speed));
    c->heading_speed = 0.0f;
}

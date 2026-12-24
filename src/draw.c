#include "ck.h"

#include <math.h>
#include <string.h>

/* The cat is a cloud of a couple of hundred balls strung along curves, drawn
 * front to back into a small depth buffer. Colour comes from the fur under
 * each pixel, light from the ball's own surface. */

typedef struct { float x, y, z; } V3;

typedef struct {
    const ck_pose* pose;
    const ck_view* view;
    ck_pic* pic;
    float cos_h, sin_h;      /* heading */
    float cos_c, sin_c;      /* camera looks slightly down */
    float roll_c, roll_s;
    float body, head, leg;   /* proportions by age */
    float fluff;
    float head_x[3], head_y[3], head_z[3];  /* head axes in cat space */
    V3 head_at;
} Rig;

static float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static float mixf(float a, float b, float t) { return a + (b - a) * t; }
static V3 v3(float x, float y, float z) { V3 v = {x, y, z}; return v; }
static V3 mix3(V3 a, V3 b, float t) { return v3(mixf(a.x, b.x, t), mixf(a.y, b.y, t), mixf(a.z, b.z, t)); }

static V3 to_screen(const Rig* g, V3 p) {
    float x = p.x * g->cos_h - p.z * g->sin_h;
    float d = p.x * g->sin_h + p.z * g->cos_h;
    float s = g->view->scale;
    return v3(g->view->ox + x * s,
              g->view->oy - (p.y * g->cos_c - d * g->sin_c) * s,
              (d * g->cos_c + p.y * g->sin_c) * s);
}

static void ball(Rig* g, V3 p, float r, ck_part part, float t, V3 rest) {
    ck_pic* pic = g->pic;
    if (pic->balls >= CK_MAX_BALLS || r <= 0.0f) return;
    ck_ball* b = &pic->ball[pic->balls++];
    V3 s = to_screen(g, p);
    b->x = s.x; b->y = s.y; b->z = s.z;
    b->r = r * g->view->scale;
    b->rest[0] = rest.x; b->rest[1] = rest.y; b->rest[2] = rest.z;
    b->t = t;
    b->part = (uint8_t)part;
    b->frame = part == CK_PART_HEAD || part == CK_PART_MUZZLE || part == CK_PART_EAR;
}

static V3 bezier(V3 a, V3 b, V3 c, V3 d, float t) {
    float u = 1.0f - t;
    float k0 = u * u * u, k1 = 3.0f * u * u * t, k2 = 3.0f * u * t * t, k3 = t * t * t;
    return v3(a.x * k0 + b.x * k1 + c.x * k2 + d.x * k3,
              a.y * k0 + b.y * k1 + c.y * k2 + d.y * k3,
              a.z * k0 + b.z * k1 + c.z * k2 + d.z * k3);
}

/* Two bones from a to b; the joint sticks out along x by the given sign. */
static V3 joint(V3 a, V3* b, float l1, float l2, float side) {
    float dx = b->x - a.x, dy = b->y - a.y, dz = b->z - a.z;
    float d = sqrtf(dx * dx + dy * dy + dz * dz) + 1e-4f;
    float reach = l1 + l2 - 0.05f;
    if (d > reach) {
        float k = reach / d;
        dx *= k; dy *= k; dz *= k;
        d = reach;
    }
    float along = (l1 * l1 - l2 * l2 + d * d) / (2.0f * d);
    float h2 = l1 * l1 - along * along;
    float h = h2 > 0.0f ? sqrtf(h2) : 0.0f;
    float ux = dx / d, uy = dy / d, uz = dz / d;
    /* Perpendicular to the limb, in the plane that contains x. */
    float px = 1.0f - ux * ux, py = -ux * uy, pz = -ux * uz;
    float pl = sqrtf(px * px + py * py + pz * pz) + 1e-4f;
    h *= side / pl;
    return v3(a.x + ux * along + px * h, a.y + uy * along + py * h, a.z + uz * along + pz * h);
}

static void limb(Rig* g, V3 a, V3 b, float ra, float rb, int n, ck_part part, float ta, float tb, float z) {
    for (int i = 0; i < n; i++) {
        float k = (float)i / (float)(n - 1);
        float t = mixf(ta, tb, k);
        ball(g, mix3(a, b, k), mixf(ra, rb, k), part, t, v3(part == CK_PART_FORE ? 9.0f : -9.0f, -14.0f * t, z));
    }
}

static void build_body(Rig* g) {
    const float* v = g->pose->v;
    float s = clampf(g->cos_h * 2.2f, -1.0f, 1.0f);   /* near side is toward the viewer */
    float k = g->body;
    V3 hip = v3(v[P_HIP_X] * k, v[P_HIP_Y] * g->leg, v[P_HIP_Z] * s * k);
    V3 chest = v3(v[P_CHEST_X] * k, v[P_CHEST_Y] * g->leg, v[P_CHEST_Z] * s * k);
    float third = (chest.x - hip.x) / 3.0f;
    V3 c1 = v3(hip.x + third, hip.y + v[P_ARCH] * 1.33f, hip.z + v[P_BEND] * 1.33f * s);
    V3 c2 = v3(chest.x - third, chest.y + v[P_ARCH] * 1.33f, chest.z + v[P_BEND] * 1.33f * s);
    float girth = v[P_GIRTH] * k * (1.0f + 0.12f * v[P_PUFF]) + 0.10f * g->fluff * k;

    for (int i = 0; i < 17; i++) {
        float t = (float)i / 16.0f;
        float r = mixf(7.3f, 7.7f, t) - 0.7f * sinf(t * 3.1416f);
        V3 p = bezier(hip, c1, c2, chest, t);
        float low = r * girth + 0.2f;
        if (p.y < low) p.y = low;
        ball(g, p, r * girth, CK_PART_BODY, t, v3(-10.0f + 20.0f * t, 0.0f, 0.0f));
    }

    /* Neck. */
    V3 nape = v3(g->head_at.x - g->head_x[0] * 1.5f, g->head_at.y - 3.2f * g->head, g->head_at.z - g->head_x[2] * 1.5f);
    for (int i = 0; i < 6; i++) {
        float t = (float)i / 5.0f;
        V3 p = mix3(v3(chest.x + 0.8f, chest.y + 1.0f, chest.z), nape, t);
        ball(g, p, mixf(6.6f, 5.2f, t) * k + 0.8f * g->fluff, CK_PART_BODY, 1.0f, v3(10.0f + 4.0f * t, 2.0f + 3.0f * t, 0.0f));
    }

    /* Legs. Left and right trade places as the cat turns around, so "near"
     * and "far" gestures survive a change of direction. */
    float w = 0.5f + 0.5f * s;
    for (int side = 0; side < 2; side++) {
        int near = side;  /* 0 is the cat's left */
        int fa = near ? P_FR_X : P_FL_X, fb = near ? P_FL_X : P_FR_X;
        int ha = near ? P_HR_X : P_HL_X, hb = near ? P_HL_X : P_HR_X;
        float fm = 0.5f * (v[P_FL_Z] + v[P_FR_Z]) * s, fh = 0.5f * (v[P_FR_Z] - v[P_FL_Z]);
        float hm = 0.5f * (v[P_HL_Z] + v[P_HR_Z]) * s, hh = 0.5f * (v[P_HR_Z] - v[P_HL_Z]);
        float out = near ? 1.0f : -1.0f;

        V3 paw = v3(mixf(v[fb], v[fa], w) * k, mixf(v[fb + 1], v[fa + 1], w) * g->leg + 1.75f * k, (fm + out * fh) * k);
        V3 shoulder = v3(chest.x + 0.6f, chest.y - 1.6f * k, chest.z + out * 3.4f * k);
        float l1 = 7.2f * g->leg, l2 = 7.6f * g->leg;
        V3 wrist = v3(paw.x - 0.6f, paw.y + 0.8f, paw.z);
        V3 elbow = joint(shoulder, &wrist, l1, l2, -1.0f);
        limb(g, shoulder, elbow, 4.3f * k, 2.9f * k, 6, CK_PART_FORE, 0.05f, 0.5f, out * 4.0f);
        limb(g, elbow, wrist, 2.9f * k, 2.15f * k, 7, CK_PART_FORE, 0.5f, 0.93f, out * 4.0f);
        ball(g, paw, 2.35f * k, CK_PART_FORE, 1.0f, v3(9.0f, -14.0f, out * 4.0f));
        ball(g, v3(paw.x + 1.3f * k, paw.y - 0.25f, paw.z), 2.05f * k, CK_PART_FORE, 1.0f, v3(10.0f, -14.0f, out * 4.0f));

        V3 foot = v3(mixf(v[hb], v[ha], w) * k, mixf(v[hb + 1], v[ha + 1], w) * g->leg + 1.75f * k, (hm + out * hh) * k);
        V3 pelvis = v3(hip.x + 0.6f, hip.y - 0.2f, hip.z + out * 3.4f * k);
        float flat = v[P_HOCK];
        V3 hock = v3(foot.x - mixf(2.6f, 6.6f, flat) * k, foot.y + mixf(6.2f, 0.5f, flat) * k, foot.z);
        V3 knee = joint(pelvis, &hock, 8.8f * k, 8.2f * k, 1.0f);
        limb(g, pelvis, knee, 5.6f * k, 3.9f * k, 6, CK_PART_HIND, 0.0f, 0.4f, out * 5.0f);
        limb(g, knee, hock, 3.7f * k, 2.1f * k, 6, CK_PART_HIND, 0.4f, 0.72f, out * 5.0f);
        limb(g, hock, foot, 2.1f * k, 2.2f * k, 5, CK_PART_HIND, 0.72f, 0.97f, out * 5.0f);
        ball(g, v3(foot.x + 1.2f * k, foot.y - 0.2f, foot.z), 2.15f * k, CK_PART_HIND, 1.0f, v3(-8.0f, -14.0f, out * 5.0f));
    }

    /* Tail: walk forward along a direction that keeps turning. */
    float up = v[P_TAIL_UP], yaw = v[P_TAIL_YAW];
    V3 p = v3(hip.x - 5.2f * k * cosf(up * 0.5f), hip.y + 2.2f * k, hip.z);
    float step = 27.0f / 19.0f * mixf(0.62f, 1.0f, g->view->age);
    float thick = 1.0f + 0.85f * g->fluff + 1.0f * v[P_PUFF];
    for (int i = 0; i < 20; i++) {
        float t = (float)i / 19.0f;
        float a = up + v[P_TAIL_CURL] * t + v[P_TAIL_HOOK] * t * t;
        float b = yaw + v[P_TAIL_SWEEP] * t;
        float plume = g->fluff + v[P_PUFF] > 0.4f ? 0.35f + 0.65f * sinf(3.0f * (0.12f + 0.8f * t)) : 1.0f;
        float r = mixf(2.1f, 1.55f, t) * mixf(0.8f, 1.0f, g->view->age) * (1.0f + (thick - 1.0f) * plume);
        if (p.y < r + 0.1f) p.y = r + 0.1f;
        ball(g, p, r, CK_PART_TAIL, t, v3(-14.0f - 24.0f * t, 0.0f, 0.0f));
        p.x -= cosf(a) * cosf(b) * step;
        p.y += sinf(a) * step;
        p.z += cosf(a) * sinf(b) * step * (fabsf(s) < 0.15f ? 0.15f : s);
    }
}

static V3 on_head(const Rig* g, float f, float u, float r) {
    return v3(g->head_at.x + g->head_x[0] * f + g->head_y[0] * u + g->head_z[0] * r,
              g->head_at.y + g->head_x[1] * f + g->head_y[1] * u + g->head_z[1] * r,
              g->head_at.z + g->head_x[2] * f + g->head_y[2] * u + g->head_z[2] * r);
}

static void build_head(Rig* g) {
    const float* v = g->pose->v;
    float q = g->head;
    static const float lump[][5] = {
        /* forward, up, side, radius, part */
        {0.0f, 0.0f, 0.0f, 8.3f, 0}, {0.2f, 0.2f, 1.6f, 8.0f, 0}, {0.2f, 0.2f, -1.6f, 8.0f, 0},
        {2.2f, -2.4f, 3.7f, 5.4f, 0}, {2.2f, -2.4f, -3.7f, 5.4f, 0}, {1.0f, 2.2f, 0.0f, 7.4f, 0},
        {6.6f, -3.4f, 1.35f, 2.7f, 1}, {6.6f, -3.4f, -1.35f, 2.7f, 1}, {6.4f, -2.4f, 0.0f, 2.6f, 1}};
    for (size_t i = 0; i < sizeof(lump) / sizeof(lump[0]); i++) {
        const float* l = lump[i];
        ball(g, on_head(g, l[0] * q, l[1] * q, l[2] * q), l[3] * q, l[4] > 0.0f ? CK_PART_MUZZLE : CK_PART_HEAD, 0.0f,
             v3(14.0f + l[0], 8.0f + l[1], l[2]));
    }
    float open = v[P_MOUTH];
    ball(g, on_head(g, 5.4f * q, (-5.0f - 2.0f * open) * q, 0.0f), 2.5f * q, CK_PART_MUZZLE, 0.0f, v3(19.0f, 3.0f, 0.0f));
    if (g->fluff > 0.0f) {
        for (int i = -1; i <= 1; i += 2)
            ball(g, on_head(g, 0.5f * q, -5.0f * q, (float)i * 5.6f * q), 3.6f * q, CK_PART_HEAD, 0.0f, v3(14.0f, 3.0f, (float)i * 6.0f));
    }
    /* Ears: stacked balls shrinking toward the tip, turned by mood. */
    for (int i = -1; i <= 1; i += 2) {
        float side = (float)i;
        float turn = v[i < 0 ? P_EAR_L : P_EAR_R];
        float back = turn < 0.0f ? -turn : 0.0f;
        float tall = mixf(1.12f, 1.0f, g->view->age);
        V3 tip = v3((turn > 0.0f ? turn * 1.6f : -back * 5.5f) - 1.0f, (12.7f - back * 5.0f) * tall, side * (6.7f + back * 4.4f));
        V3 base = v3(-0.2f, 5.0f, side * 4.5f);
        for (int j = 0; j < 9; j++) {
            float t = (float)j / 8.0f;
            V3 p = mix3(base, tip, t);
            float r = mixf(4.0f, 0.7f, t);
            ball(g, on_head(g, p.x * q, p.y * q, p.z * q), r * q, CK_PART_EAR, t, v3(14.0f, 14.0f, side * 6.0f));
        }
    }
}

static void splat(ck_pic* pic, int index) {
    const ck_ball* b = &pic->ball[index];
    int x0 = (int)floorf(b->x - b->r), x1 = (int)ceilf(b->x + b->r);
    int y0 = (int)floorf(b->y - b->r), y1 = (int)ceilf(b->y + b->r);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > pic->x1) x1 = pic->x1;
    if (y1 > pic->y1) y1 = pic->y1;
    float r2 = b->r * b->r;
    for (int y = y0; y < y1; y++) {
        float dy = (float)y + 0.5f - b->y;
        for (int x = x0; x < x1; x++) {
            float dx = (float)x + 0.5f - b->x;
            float q = r2 - dx * dx - dy * dy;
            int at = y * CK_PIC_W + x;
            if (q <= 0.0f || b->z + b->r <= pic->depth[at]) continue;
            float z = b->z + sqrtf(q);
            if (z > pic->depth[at]) { pic->depth[at] = z; pic->hit[at] = (int16_t)index; }
        }
    }
}

static uint8_t byte(float x) { return (uint8_t)(clampf(x, 0.0f, 1.0f) * 255.0f + 0.5f); }

static void plot(ck_pic* pic, int x, int y, ck_color c, float alpha) {
    if (x < 0 || y < 0 || x >= pic->x1 || y >= pic->y1) return;
    uint8_t* p = &pic->rgba[(y * CK_PIC_W + x) * 4];
    if (!p[3]) return;
    p[0] = byte(mixf((float)p[0] / 255.0f, c.r, alpha));
    p[1] = byte(mixf((float)p[1] / 255.0f, c.g, alpha));
    p[2] = byte(mixf((float)p[2] / 255.0f, c.b, alpha));
}

/* A face detail anchored on the head. It sits still on whole pixels, so eyes
 * keep one shape instead of shimmering as the head turns. Returns how squarely
 * the spot faces the viewer. */
static float anchor(const Rig* g, float f, float u, float r, float* x, float* y) {
    float len = sqrtf(f * f + u * u + r * r);
    V3 o = to_screen(g, g->head_at);
    V3 p = to_screen(g, on_head(g, f * g->head, u * g->head, r * g->head));
    *x = p.x; *y = p.y;
    return (p.z - o.z) / (len * g->head * g->view->scale);
}

static void draw_face(const Rig* g, const ck_coat* coat) {
    static const ck_color iris[6] = {
        {0.60f, 0.78f, 0.33f}, {0.78f, 0.74f, 0.34f}, {0.97f, 0.75f, 0.22f}, {0.90f, 0.50f, 0.16f}, {0.42f, 0.70f, 0.96f}, {0.42f, 0.82f, 0.80f}};
    const ck_color ink = {0.10f, 0.07f, 0.09f}, pink = {0.93f, 0.55f, 0.55f}, black = {0.05f, 0.03f, 0.06f};
    const ck_color light = {1.0f, 0.99f, 0.94f}, mouth_in = {0.62f, 0.20f, 0.24f}, tongue = {0.96f, 0.56f, 0.58f};
    const float* v = g->pose->v;
    ck_pic* pic = g->pic;
    float s = g->view->scale * g->head;
    float baby = mixf(1.18f, 1.0f, g->view->age);
    float s2 = g->cos_h < 0.0f ? -1.0f : 1.0f;

    for (int i = -1; i <= 1; i += 2) {
        float x, y;
        float face = anchor(g, 7.4f, 0.4f, (float)i * 3.7f, &x, &y);
        if (face < 0.18f) continue;
        int slot = i > 0;
        pic->eyes |= 1 << slot;
        pic->eye_x[slot] = x;
        pic->eye_y[slot] = y;
        float wide = 2.35f * s * baby * clampf(0.3f + face, 0.5f, 1.0f), tall = 2.3f * s * baby;
        float lid = clampf(v[P_LID], 0.0f, 1.0f);
        float cx = floorf(x) + 0.5f, cy = floorf(y) + 0.5f;
        ck_color eye = iris[i < 0 ? coat->eye_left : coat->eye_right];
        int rx = (int)ceilf(wide) + 1, ry = (int)ceilf(tall) + 1;
        for (int dy = -ry; dy <= ry; dy++) {
            for (int dx = -rx; dx <= rx; dx++) {
                float px = (float)dx, py = (float)dy;
                int ix = (int)floorf(cx) + dx, iy = (int)floorf(cy) + dy;
                if (lid < 0.12f) {
                    /* Shut: a content upward curve. */
                    float curve = 0.55f * s - px * px / (wide * 1.9f);
                    if (fabsf(px) <= wide && fabsf(py - curve) < 0.55f * (s > 1.0f ? s : 1.0f)) plot(pic, ix, iy, ink, 0.95f);
                    continue;
                }
                float ex = px / (wide + 0.35f), ey = py / (tall + 0.35f);
                float d = ex * ex + ey * ey;
                float cover = -tall * 0.94f + 2.0f * tall * (1.0f - lid) - (float)i * s2 * px * 0.14f;
                if (d > 1.3f || py < cover - 1.0f) continue;
                if (d > 1.0f) { plot(pic, ix, iy, ink, py < 0.0f ? 0.8f : 0.3f); continue; }
                if (py < cover) { plot(pic, ix, iy, ink, 0.92f); continue; }
                float gx = px - v[P_GAZE_X] * wide * 0.42f, gy = py + v[P_GAZE_Y] * tall * 0.3f;
                float pw = mixf(0.30f, 1.75f, v[P_PUPIL]) * s, ph = 1.85f * s;
                int pupil = gx * gx / (pw * pw) + gy * gy / (ph * ph) < 1.0f;
                plot(pic, ix, iy, pupil ? black : eye, 1.0f);
            }
        }
        if (lid > 0.45f) {
            int hx = (int)floorf(cx - wide * 0.35f), hy = (int)floorf(cy - tall * 0.38f);
            int n = s > 1.6f ? 2 : 1;
            for (int a = 0; a < n; a++) for (int b = 0; b < n; b++) plot(pic, hx + a, hy + b, light, 0.95f);
        }
    }

    float x, y;
    float face = anchor(g, 9.0f, -1.6f, 0.0f, &x, &y);
    if (face < 0.12f) return;
    int cx = (int)floorf(x), cy = (int)floorf(y);
    int n = (int)(s + 0.5f);
    if (n < 1) n = 1;
    ck_color nose = coat->white == CK_ALL_WHITE || coat->white == CK_HIGH_WHITE || coat->orange == CK_ORANGE ? pink :
                    coat->agouti ? (ck_color){0.74f, 0.40f, 0.36f} : (ck_color){0.34f, 0.22f, 0.24f};
    for (int j = 0; j < 2 * n; j++) {
        int half = (int)(1.0f * s) - j / 2;
        for (int dx = -half; dx <= half; dx++) plot(pic, cx + dx, cy + j, nose, 1.0f);
    }
    float open = v[P_MOUTH];
    int my = cy + 2 * n;
    if (open > 0.15f) {
        int h = (int)(open * 4.6f * s), wide = (int)(1.7f * s);
        for (int dy = 0; dy <= h; dy++)
            for (int dx = -wide; dx <= wide; dx++) {
                float ex = (float)dx / ((float)wide + 0.4f), ey = ((float)dy - (float)h * 0.5f) / ((float)h * 0.5f + 0.6f);
                if (ex * ex + ey * ey < 1.0f) plot(pic, cx + dx, my + dy, dy > h * 2 / 3 ? tongue : mouth_in, 1.0f);
            }
    } else {
        for (int j = 0; j < n; j++) plot(pic, cx, my + j, ink, 0.55f);
        for (int dx = 1; dx <= 2 * n; dx++) {
            int dy = n + (dx <= n ? 0 : -1);
            plot(pic, cx + dx, my + dy, ink, 0.5f);
            plot(pic, cx - dx, my + dy, ink, 0.5f);
        }
    }
    pic->eyes |= 4;
    pic->mouth_x = x;
    pic->mouth_y = (float)my;
}

void ck_view_default(ck_view* v) {
    memset(v, 0, sizeof(*v));
    v->w = 88; v->h = 64;
    v->ox = 40.0f; v->oy = 58.0f;
    v->scale = 1.0f;
    v->age = 1.0f;
    v->light.dir[0] = -0.45f; v->light.dir[1] = -0.62f; v->light.dir[2] = 0.64f;
    v->light.key = (ck_color){1.08f, 1.0f, 0.90f};
    v->light.fill = (ck_color){0.62f, 0.60f, 0.72f};
}

void ck_draw(ck_pic* pic, const ck_view* view, const ck_coat* coat, const ck_pose* pose) {
    Rig g;
    memset(&g, 0, sizeof(g));
    int w = view->w < 1 ? 1 : view->w > CK_PIC_W ? CK_PIC_W : view->w;
    int h = view->h < 1 ? 1 : view->h > CK_PIC_H ? CK_PIC_H : view->h;
    pic->balls = 0;
    pic->eyes = 0;
    pic->lid = pose->v[P_LID];
    pic->x0 = pic->y0 = 0;
    pic->x1 = w; pic->y1 = h;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            pic->depth[y * CK_PIC_W + x] = -1e9f;
            pic->hit[y * CK_PIC_W + x] = -1;
        }
    for (int y = 0; y < CK_PIC_H; y++) memset(&pic->rgba[y * CK_PIC_W * 4], 0, (size_t)w * 4U);

    const float* v = pose->v;
    g.pose = pose; g.view = view; g.pic = pic;
    g.cos_h = cosf(view->heading); g.sin_h = sinf(view->heading);
    g.cos_c = cosf(0.16f); g.sin_c = sinf(0.16f);
    g.roll_c = cosf(v[P_ROLL]); g.roll_s = sinf(v[P_ROLL]);
    g.body = mixf(0.60f, coat->size, view->age);
    g.head = mixf(0.80f, 0.5f + 0.5f * coat->size, view->age);
    g.leg = mixf(0.50f, coat->size, view->age);
    g.fluff = coat->longhair ? mixf(0.7f, 1.0f, view->age) : 0.0f;

    /* The head turns toward the viewer whichever way the cat walks. */
    float s = clampf(g.cos_h * 2.2f, -1.0f, 1.0f);
    float yaw = v[P_YAW] * s, pitch = v[P_PITCH], tilt = v[P_TILT] * s;
    float cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch), ct = cosf(tilt), st = sinf(tilt);
    V3 f = v3(cy * cp, sp, sy * cp), r0 = v3(-sy, 0.0f, cy);
    V3 u0 = v3(-cy * sp, cp, -sy * sp);
    V3 u = v3(u0.x * ct + r0.x * st, u0.y * ct + r0.y * st, u0.z * ct + r0.z * st);
    V3 r = v3(r0.x * ct - u0.x * st, r0.y * ct - u0.y * st, r0.z * ct - u0.z * st);
    g.head_x[0] = f.x; g.head_x[1] = f.y; g.head_x[2] = f.z;
    g.head_y[0] = u.x; g.head_y[1] = u.y; g.head_y[2] = u.z;
    g.head_z[0] = r.x; g.head_z[1] = r.y; g.head_z[2] = r.z;
    g.head_at = v3(v[P_HEAD_X] * g.body, v[P_CHEST_Y] * g.leg + (v[P_HEAD_Y] - v[P_CHEST_Y]) * mixf(0.86f, 1.0f, view->age),
                   v[P_HEAD_Z] * s * g.body);
    float low = 7.2f * g.head;
    if (g.head_at.y < low) g.head_at.y = low;

    build_body(&g);
    build_head(&g);
    for (int i = 0; i < pic->balls; i++) splat(pic, i);

    float lx = view->light.dir[0], ly = view->light.dir[1], lz = view->light.dir[2];
    int minx = w, miny = h, maxx = 0, maxy = 0;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            int at = y * CK_PIC_W + x;
            if (pic->hit[at] < 0) continue;
            const ck_ball* b = &pic->ball[pic->hit[at]];
            float z = pic->depth[at];
            float nx = ((float)x + 0.5f - b->x) / b->r, ny = ((float)y + 0.5f - b->y) / b->r, nz = (z - b->z) / b->r;

            /* Undo camera, heading, and head or roll so the pattern is fixed
             * to the fur instead of the screen. */
            float wy = -ny * g.cos_c + nz * g.sin_c, wd = nz * g.cos_c + ny * g.sin_c;
            V3 c = v3(nx * g.cos_h + wd * g.sin_h, wy, -nx * g.sin_h + wd * g.cos_h);
            float n[3];
            if (b->frame) {
                n[0] = c.x * f.x + c.y * f.y + c.z * f.z;
                n[1] = c.x * u.x + c.y * u.y + c.z * u.z;
                n[2] = c.x * r.x + c.y * r.y + c.z * r.z;
            } else {
                float side = c.z * (s < 0.0f ? -1.0f : 1.0f);
                n[0] = c.x;
                n[1] = c.y * g.roll_c - side * g.roll_s;
                n[2] = side * g.roll_c + c.y * g.roll_s;
                if (s < 0.0f) n[2] = -n[2];
            }
            float inv = b->r / view->scale;
            float p[3] = {b->rest[0] + n[0] * inv, b->rest[1] + n[1] * inv, b->rest[2] + n[2] * inv};
            ck_color fur = ck_coat_at(coat, (ck_part)b->part, b->t, n, p);
            if (b->part == CK_PART_EAR && n[0] > 0.55f && b->t > 0.05f && b->t < 0.72f) {
                fur.r = mixf(fur.r, 0.88f, 0.6f); fur.g = mixf(fur.g, 0.56f, 0.6f); fur.b = mixf(fur.b, 0.55f, 0.6f);
            }

            float lit = nx * lx + ny * ly + nz * lz;
            float band = lit > 0.62f ? 1.0f : lit > 0.12f ? 0.74f : lit > -0.25f ? 0.42f : 0.16f;
            float edge = 0.0f, open = 0.0f;
            static const int step[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
            for (int i = 0; i < 4; i++) {
                int qx = x + step[i][0], qy = y + step[i][1];
                float q = qx < 0 || qy < 0 || qx >= w || qy >= h ? -1e9f : pic->depth[qy * CK_PIC_W + qx];
                if (q < -1e8f) open = 1.0f;
                else if (z - q > 2.6f * view->scale) edge = 1.0f;
            }
            ck_color k = view->light.key, m = view->light.fill;
            float shade = edge > 0.0f ? 0.60f : 1.0f;
            float rim = open > 0.0f ? (lit > 0.15f ? 0.10f : 0.0f) : 0.0f;
            if (open > 0.0f && lit <= 0.15f) shade *= 0.72f;
            float cr = fur.r * mixf(m.r, k.r, band) * shade + rim * k.r;
            float cg = fur.g * mixf(m.g, k.g, band) * shade + rim * k.g;
            float cb = fur.b * mixf(m.b, k.b, band) * shade + rim * k.b;
            uint8_t* out = &pic->rgba[at * 4];
            out[0] = byte(cr); out[1] = byte(cg); out[2] = byte(cb); out[3] = 255;
            if (x < minx) minx = x;
            if (x >= maxx) maxx = x + 1;
            if (y < miny) miny = y;
            if (y >= maxy) maxy = y + 1;
        }
    }
    V3 hs = to_screen(&g, g.head_at);
    pic->head_x = hs.x; pic->head_y = hs.y;
    pic->mouth_x = hs.x; pic->mouth_y = hs.y;
    draw_face(&g, coat);
    if (maxx <= minx) minx = miny = maxx = maxy = 0;
    pic->x0 = minx; pic->y0 = miny; pic->x1 = maxx; pic->y1 = maxy;
}

#include "ck.h"

#include <math.h>
#include <string.h>

/* Acuity falls off as 1 / (1 + E / 2.3): the smallest detail at E degrees is
 * that many times one arc minute. */
#define ACUITY (1.0f / 60.0f)
#define E2 2.3f

enum { LIGHT, CONTRAST, FLICKER, ACROSS, UPDOWN, ACROSS_SIZE, UPDOWN_SIZE, RED, BLUE, SPARE_L, SPARE_C };

void ck_eye_open(ck_eye_view* e, int w, int h, float px_deg, float degrees) {
    memset(e, 0, sizeof(*e));
    e->w = w; e->h = h;
    e->px_deg = px_deg;
    e->degrees = degrees;
    float smallest = ACUITY * (1.0f + degrees / E2);
    int step = (int)(smallest / px_deg + 0.5f);
    if (step < 1) step = 1;
    while ((w + step - 1) / step > CK_GRID || (h + step - 1) / step > CK_GRID) step++;
    e->step = step;
    e->gw = (w + step - 1) / step;
    e->gh = (h + step - 1) / step;
    /* Pools half the angle across, overlapping by half. */
    float across = 0.5f * degrees / px_deg / (float)step;
    e->pool_r = 0.5f * across;
    if (e->pool_r < 1.5f) e->pool_r = 1.5f;
    int nx = 1 + (int)((float)e->gw / e->pool_r * 0.5f), ny = 1 + (int)((float)e->gh / e->pool_r * 0.5f);
    if (nx > 3) nx = 3;
    if (ny > 3) ny = 3;
    for (int j = 0; j < ny; j++)
        for (int i = 0; i < nx; i++) {
            e->pool_x[e->pools] = (float)e->gw * ((float)i + 0.5f) / (float)nx;
            e->pool_y[e->pools] = (float)e->gh * ((float)j + 0.5f) / (float)ny;
            e->pools++;
        }
}

void ck_eye_frame(ck_eye_view* e, const ck_px* px, int stride, ck_px back) {
    static const float inv = 1.0f / 255.0f;
    float light[CK_GRID * CK_GRID], red[CK_GRID * CK_GRID], blue[CK_GRID * CK_GRID];
    for (int gy = 0; gy < e->gh; gy++)
        for (int gx = 0; gx < e->gw; gx++) {
            float r = 0.0f, g = 0.0f, b = 0.0f, n = 0.0f;
            for (int y = gy * e->step; y < (gy + 1) * e->step && y < e->h; y++)
                for (int x = gx * e->step; x < (gx + 1) * e->step && x < e->w; x++) {
                    ck_px p = px[y * stride + x];
                    if (!p.a) p = back;
                    r += p.r; g += p.g; b += p.b; n += 1.0f;
                }
            r *= inv / n; g *= inv / n; b *= inv / n;
            int at = gy * CK_GRID + gx;
            light[at] = 0.30f * r + 0.59f * g + 0.11f * b;
            red[at] = r - g;
            blue[at] = b - 0.5f * (r + g);
        }
    for (int p = 0; p < e->pools; p++) {
        float s[CK_POOL_STATS] = {0.0f}, sum = 0.0f, sum2 = 0.0f, w = 0.0f;
        float sigma = e->pool_r * 0.8f;
        for (int y = 0; y < e->gh; y++)
            for (int x = 0; x < e->gw; x++) {
                float dx = ((float)x + 0.5f - e->pool_x[p]) / sigma, dy = ((float)y + 0.5f - e->pool_y[p]) / sigma;
                float d = dx * dx + dy * dy;
                if (d > 9.0f) continue;
                float k = expf(-0.5f * d);
                int at = y * CK_GRID + x;
                float v = light[at];
                w += k;
                sum += k * v;
                sum2 += k * v * v;
                s[RED] += k * red[at];
                s[BLUE] += k * blue[at];
                if (e->frames && x > 0 && y > 0 && x < e->gw - 1 && y < e->gh - 1) {
                    float ix = 0.5f * (light[at + 1] - light[at - 1]), iy = 0.5f * (light[at + CK_GRID] - light[at - CK_GRID]);
                    float it = v - e->last[at];
                    s[FLICKER] += k * it * it;
                    s[ACROSS] -= k * ix * it;
                    s[UPDOWN] -= k * iy * it;
                }
            }
        if (w <= 0.0f) continue;
        for (int i = 0; i < CK_POOL_STATS; i++) s[i] /= w;
        s[LIGHT] = sum / w;
        float var = sum2 / w - s[LIGHT] * s[LIGHT];
        s[CONTRAST] = var > 0.0f ? sqrtf(var) : 0.0f;
        s[FLICKER] = sqrtf(s[FLICKER]);
        /* Signed root keeps small motions visible next to large ones. */
        s[ACROSS] = s[ACROSS] < 0.0f ? -sqrtf(-s[ACROSS]) : sqrtf(s[ACROSS]);
        s[UPDOWN] = s[UPDOWN] < 0.0f ? -sqrtf(-s[UPDOWN]) : sqrtf(s[UPDOWN]);
        s[ACROSS_SIZE] = fabsf(s[ACROSS]);
        s[UPDOWN_SIZE] = fabsf(s[UPDOWN]);
        for (int i = 0; i < CK_POOL_STATS; i++) {
            float v = i == SPARE_L ? s[LIGHT] : i == SPARE_C ? s[CONTRAST] : s[i];
            e->sum[p * CK_POOL_STATS + i] += v;
            e->square[p * CK_POOL_STATS + i] += v * v;
        }
    }
    memcpy(e->last, light, sizeof(light));
    e->frames++;
}

int ck_eye_close(const ck_eye_view* e, float out[CK_FEATURES]) {
    memset(out, 0, sizeof(float) * CK_FEATURES);
    float n = e->frames > 0 ? (float)e->frames : 1.0f;
    for (int i = 0; i < e->pools * CK_POOL_STATS; i++) {
        float mean = e->sum[i] / n, var = e->square[i] / n - mean * mean;
        float sd = var > 0.0f ? sqrtf(var) : 0.0f;
        int k = i % CK_POOL_STATS;
        /* For brightness and contrast the change over the glimpse matters as
         * much as the level; for signed motion only its swing does. */
        out[i] = k == SPARE_L || k == SPARE_C || k == ACROSS || k == UPDOWN ? sd : mean;
    }
    return e->pools * CK_POOL_STATS;
}

static float gauss(ck_rng* r) {
    float a = ck_randf(r), b = ck_randf(r);
    if (a < 1e-7f) a = 1e-7f;
    return sqrtf(-2.0f * logf(a)) * cosf(6.2831853f * b);
}

/* Noise in proportion to the signal, over a floor of a hundredth of full
 * brightness. */
static float sense(float v, float weber, ck_rng* r) { return v + (weber * fabsf(v) + 0.01f) * gauss(r); }

void ck_observer_train(ck_observer* o, const float* rows, const uint8_t* labels, int n, int features, float weber, ck_rng* r) {
    memset(o, 0, sizeof(*o));
    o->features = features;
    for (int i = 0; i < n; i++) {
        o->count[labels[i]]++;
        for (int f = 0; f < features; f++) o->mean[labels[i]][f] += rows[i * CK_FEATURES + f];
    }
    for (int c = 0; c < CK_CLASSES; c++)
        for (int f = 0; f < features; f++) if (o->count[c]) o->mean[c][f] /= (float)o->count[c];
    for (int i = 0; i < n; i++)
        for (int f = 0; f < features; f++) {
            float d = sense(rows[i * CK_FEATURES + f], weber, r) - o->mean[labels[i]][f];
            o->var[f] += d * d / (float)n;
        }
}

int ck_observer_guess(const ck_observer* o, const float* row, float weber, ck_rng* r) {
    float score[CK_CLASSES] = {0.0f};
    for (int f = 0; f < o->features; f++) {
        float v = sense(row[f], weber, r);
        for (int c = 0; c < CK_CLASSES; c++) {
            float d = v - o->mean[c][f];
            score[c] += d * d / (o->var[f] + 1e-8f);
        }
    }
    int best = 0;
    for (int c = 1; c < CK_CLASSES; c++) if (o->count[c] && score[c] < score[best]) best = c;
    return best;
}

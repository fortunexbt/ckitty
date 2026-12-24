#include "ck.h"

#include <math.h>
#include <string.h>

void ck_moth_init(ck_moth* m, float x, float y, uint32_t seed) {
    memset(m, 0, sizeof(*m));
    m->x = m->goal_x = x;
    m->y = m->goal_y = y;
    m->rng.s = ck_mix(seed);
}

void ck_moth_step(ck_moth* m, float dt, float home_x, float home_y, float roam) {
    if (!(dt > 0.0f)) return;
    if (dt > 0.05f) dt = 0.05f;
    float before = floorf(m->clock * 1.4f);
    m->clock += dt;
    if (!m->led && floorf(m->clock * 1.4f) != before) {
        m->goal_x = home_x + (ck_randf(&m->rng) - 0.5f) * 2.0f * roam;
        m->goal_y = home_y + (ck_randf(&m->rng) - 0.5f) * roam;
    }
    /* Moths do not fly straight at anything. */
    float gx = m->goal_x + 5.0f * sinf(m->clock * 7.3f) + 3.0f * sinf(m->clock * 3.1f + 1.0f);
    float gy = m->goal_y + 4.0f * sinf(m->clock * 9.7f + 2.0f) + 3.0f * cosf(m->clock * 4.3f);
    float k = m->led ? 70.0f : 18.0f, c = m->led ? 11.0f : 6.0f;
    m->vx += ((gx - m->x) * k - m->vx * c) * dt;
    m->vy += ((gy - m->y) * k - m->vy * c) * dt;
    m->x += m->vx * dt;
    m->y += m->vy * dt;
}

#include "ab_flow.h"
#include <math.h>

#define AB_RAD      0.01745329252f
#define AB_LIMIT_MS 15000U
#define AB_GAP_MS   40U

void ab_reset(AbTracker* t, AbReading* r, uint32_t now) {
    *t = (AbTracker){.last = now, .started = now, .quiet = now};
    *r = (AbReading){.stage = AbZero};
}

/* Reuse the bias only while the same gyro is running continuously. */
bool ab_restart(AbTracker* t, AbReading* r, uint32_t now) {
    if(r->stage != AbDone && r->stage != AbAimB) return false;
    if(now - t->last > (r->stage == AbDone ? 30000U : AB_GAP_MS)) return false;
    t->last = now;
    for(unsigned i = 0; i < 3; ++i)
        t->previous[i] = 0;
    *r = (AbReading){.stage = AbAimA};
    return true;
}

/* Average eight ~100 ms blocks. One bump ages out of the sliding window
 * instead of restarting calibration for every noisy sample. */
static void zero_sample(AbTracker* t, AbReading* r, uint32_t now, const float dps[3]) {
    if(!t->samples) t->quiet = now;
    for(unsigned i = 0; i < 3; ++i) {
        t->sum[i] += dps[i];
        t->squared += dps[i] * dps[i];
    }
    ++t->samples;
    if(now - t->quiet < 90) return;
    float variance = t->squared / t->samples;
    for(unsigned i = 0; i < 3; ++i) {
        float mean = t->sum[i] / t->samples;
        t->blocks[t->slot][i] = mean;
        variance -= mean * mean;
        t->sum[i] = 0;
    }
    t->samples = 0;
    t->squared = 0;
    t->slot = (t->slot + 1) % 8;
    if(variance > 16)
        t->count = 0;
    else if(t->count < 8)
        ++t->count;
    r->zero_progress = t->count;
    if(t->count < 8) return;
    float spread = 0;
    for(unsigned i = 0; i < 3; ++i) {
        t->bias[i] = 0;
        for(unsigned j = 0; j < 8; ++j)
            t->bias[i] += t->blocks[j][i] / 8;
        if(fabsf(t->bias[i]) > 15) {
            r->zero_progress = 0;
            return;
        }
        for(unsigned j = 0; j < 8; ++j) {
            float error = t->blocks[j][i] - t->bias[i];
            spread += error * error / 8;
        }
    }
    if(spread > 1.44f) {
        r->zero_progress = 6;
        return;
    }
    r->stage = AbAimA;
}

/* Express the fixed first sightline in the current sensor frame. Inverse
 * Rodrigues steps use body rates, so roll about the beam adds no separation.
 * Board 1.1 beam is parallel to QMI X. Reversing both rays leaves the angle unchanged. */
static float advance(float v[3], const float w[3]) {
    float angle = sqrtf(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]);
    if(angle > 0) {
        float c = cosf(angle), s = sinf(angle) / angle;
        float k = (1 - c) * (v[0] * w[0] + v[1] * w[1] + v[2] * w[2]) / (angle * angle);
        float cross[] = {
            v[1] * w[2] - v[2] * w[1], v[2] * w[0] - v[0] * w[2], v[0] * w[1] - v[1] * w[0]};
        for(unsigned i = 0; i < 3; ++i)
            v[i] = c * v[i] + s * cross[i] + k * w[i];
    }
    return atan2f(sqrtf(v[1] * v[1] + v[2] * v[2]), v[0]) / AB_RAD;
}

void ab_update(AbTracker* t, AbReading* r, uint32_t now, const float* dps, bool busy) {
    if(r->stage == AbLost || r->stage == AbDone) return;
    uint32_t dt = now - t->last;
    uint32_t elapsed = now - t->started;
    if((r->stage == AbAimB && elapsed >= AB_LIMIT_MS) || dt > (t->seen ? AB_GAP_MS : 500U)) {
        r->stage = AbLost;
        return;
    }
    if(!dps) return;
    t->seen = true;
    t->last = now;
    if(r->stage == AbZero) {
        if(elapsed < 120) return; /* discard startup transients */
        zero_sample(t, r, now, dps);
        return;
    }
    float delta[3];
    for(unsigned i = 0; i < 3; ++i) {
        if(fabsf(dps[i]) >= 500) {
            r->stage = AbLost;
            return;
        }
        float rate = dps[i] - t->bias[i];
        delta[i] = (rate + t->previous[i]) * (0.0005f * AB_RAD * dt);
        t->previous[i] = rate;
    }
    if(busy) {
        /* Bound the actual beam excursion. High-frequency tremor and pure roll
         * must not accumulate as travel. Average sampled rays in the current frame. */
        float deviation = advance(t->shot_ray, delta);
        if(deviation > t->peak) t->peak = deviation;
        if(t->peak > 1.2f) t->moved = true;
        advance(t->average, delta);
        t->average[0] += 1;
    }
    if(r->stage == AbAimB) {
        r->angle_deg = advance(t->ray, delta);
        r->seconds_left = (AB_LIMIT_MS - elapsed + 999) / 1000;
    }
}

bool ab_begin(AbTracker* t, const AbReading* r, uint32_t now) {
    if((r->stage != AbAimA && r->stage != AbAimB) || now - t->last > AB_GAP_MS) return false;
    for(unsigned i = 0; i < 3; ++i)
        t->shot_ray[i] = t->average[i] = i == 0 ? 1 : 0;
    t->peak = 0;
    t->moved = false;
    return true;
}

bool ab_accept(AbTracker* t, AbReading* r, uint32_t now, uint32_t mm) {
    if(!mm || t->moved || now - t->last > AB_GAP_MS) return false;
    if(r->stage != AbAimA && r->stage != AbAimB) return false;
    float* v = t->average;
    float length = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if(length < 0.5f) return false;
    for(unsigned i = 0; i < 3; ++i)
        v[i] /= length;
    if(t->peak > 0.4f) r->approximate = true;
    if(r->stage == AbAimA) {
        r->a_mm = mm;
        for(unsigned i = 0; i < 3; ++i)
            t->ray[i] = v[i];
        t->started = now;
        r->seconds_left = AB_LIMIT_MS / 1000;
        r->stage = AbAimB;
        return true;
    }
    if(r->stage != AbAimB || now - t->started >= AB_LIMIT_MS) return false;
    r->b_mm = mm;
    float* u = t->ray;
    float x = u[1] * v[2] - u[2] * v[1], y = u[2] * v[0] - u[0] * v[2],
          z = u[0] * v[1] - u[1] * v[0];
    float dot = u[0] * v[0] + u[1] * v[1] + u[2] * v[2];
    r->angle_deg = atan2f(sqrtf(x * x + y * y + z * z), dot) / AB_RAD;
    /* Half-angle form of the cosine law avoids cancellation for nearby points. */
    float a = r->a_mm, b = mm, h = sinf(r->angle_deg * (0.5f * AB_RAD));
    r->span_mm = sqrtf((a - b) * (a - b) + 4 * a * b * h * h);
    t->last = now;
    r->stage = AbDone;
    return true;
}

AbStream ab_next_frame(AbStream stream) {
    if(stream == AbDrain) return AbCapture;
    if(stream == AbCapture) return AbPreview;
    return stream;
}

bool ab_auto_ready(AbStream stream, AbStage stage, bool ready) {
    return stream == AbAuto && ready && (stage == AbAimA || stage == AbAimB);
}

bool ab_point_matches(AbStage stage, bool point_a) {
    return stage == (point_a ? AbAimA : AbAimB);
}

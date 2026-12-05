/* SPDX-License-Identifier: GPL-3.0-only */
/* ACD-1's voice building blocks, shared by the acid bass, the lead and the pad: a cheap saturator, polyBLEP
 * oscillators, one-pole coefficients, a state-variable filter (zero-delay feedback) and an ADSR. Float only, no
 * libm (fastmath.h); all static inline. */
#pragma once
#include "fastmath.h"

/* a cheap tanh: Pade (3,2), exact enough for a saturator, flat at +-1 past |x| = 3 */
static inline float vx_soft(float x)
{
    float x2;
    if (x > 3.0f)
        return 1.0f;
    if (x < -3.0f)
        return -1.0f;
    x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

/* polyBLEP: the step's correction near a wrap (t the phase 0..1, dt the phase step) */
static inline float vx_blep(float t, float dt)
{
    if (t < dt) {
        t /= dt;
        return t + t - t * t - 1.0f;
    }
    if (t > 1.0f - dt) {
        t = (t - 1.0f) / dt;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}

/* a one-pole's coefficient per `frames` for a time constant tau (seconds): the fraction moved each time */
static inline float vx_coef(float tau, float frames, float sr)
{
    if (tau <= 0.0f)
        return 1.0f;
    return 1.0f - fm_expf(-frames / (tau * sr));
}

/* a knob 0..1 to a time from lo to hi seconds, exponentially */
static inline float vx_time(float knob, float lo, float hi)
{
    return lo * fm_powf(hi / lo, fm_clampf(knob, 0.0f, 1.0f));
}

/* the oscillators' waves */
enum { VX_SAW, VX_PULSE, VX_TRI, VX_NWAVE };

/* one sample of a band-limited wave at phase t (0..1), phase step dt; duty for the pulse (0.05..0.95) */
static inline float vx_osc(int wave, float t, float dt, float duty)
{
    if (wave == VX_PULSE) {
        float t2 = t - duty;
        if (t2 < 0.0f)
            t2 += 1.0f;
        return (t < duty ? 1.0f : -1.0f) + vx_blep(t, dt) - vx_blep(t2, dt);
    }
    if (wave == VX_TRI)                /* naive: its harmonics fall fast enough */
        return t < 0.5f ? 4.0f * t - 1.0f : 3.0f - 4.0f * t;
    return 2.0f * t - 1.0f - vx_blep(t, dt);
}

static inline float vx_wrap(float t)
{
    return t >= 1.0f ? t - 1.0f : t;
}

/* MIDI note (fractional) to a phase step */
static inline float vx_dphase(float note, float sr)
{
    float d = 440.0f * fm_exp2f((note - 69.0f) * (1.0f / 12.0f)) / sr;
    return d > 0.45f ? 0.45f : d;
}

/* the state-variable filter (Zavalishin's TPT form): set its coefficients, then run it a sample at a time */
typedef struct {
    float a1, a2, a3;                  /* coefficients */
    float ic1, ic2;                    /* states */
} vx_svf_t;

static inline void vx_svf_set(vx_svf_t *f, float fc, float res, float sr)
{
    float g, k;
    fc = fm_clampf(fc, 20.0f, 0.42f * sr);
    g = fm_tanf(FM_PI * fc / sr);
    k = 2.0f - 1.96f * fm_clampf(res, 0.0f, 1.0f);   /* res 1: a Q of 25, just short of ringing */
    f->a1 = 1.0f / (1.0f + g * (g + k));
    f->a2 = g * f->a1;
    f->a3 = g * f->a2;
}

/* the low-pass output */
static inline float vx_svf_lp(vx_svf_t *f, float x)
{
    float v3 = x - f->ic2;
    float v1 = f->a1 * f->ic1 + f->a2 * v3;
    float v2 = f->ic2 + f->a2 * f->ic1 + f->a3 * v3;
    f->ic1 = 2.0f * v1 - f->ic1;
    f->ic2 = 2.0f * v2 - f->ic2;
    return v2;
}

static inline void vx_svf_flush(vx_svf_t *f)
{
    f->ic1 = fm_flush(f->ic1);
    f->ic2 = fm_flush(f->ic2);
}

/* an ADSR, stepped once a control step; times in seconds, sustain 0..1 */
enum { VX_IDLE, VX_ATTACK, VX_DECAY, VX_SUSTAIN, VX_RELEASE };
typedef struct {
    float v;                           /* 0..1 */
    int stage;
} vx_env_t;

static inline void vx_env_on(vx_env_t *e)
{
    e->stage = VX_ATTACK;              /* from where it is: no click on a retrigger */
}

static inline void vx_env_off(vx_env_t *e)
{
    if (e->stage != VX_IDLE)
        e->stage = VX_RELEASE;
}

static inline float vx_env_step(vx_env_t *e, float a, float d, float s, float r, float frames, float sr)
{
    switch (e->stage) {
    case VX_ATTACK:
        /* toward 1.3, stopped at 1: a curve that keeps rising instead of creeping to the top */
        e->v += (1.3f - e->v) * vx_coef(a, frames, sr);
        if (e->v >= 1.0f) {
            e->v = 1.0f;
            e->stage = VX_DECAY;
        }
        break;
    case VX_DECAY:
        e->v += (s - e->v) * vx_coef(d, frames, sr);
        if (fm_fabsf(e->v - s) < 1e-4f)
            e->stage = VX_SUSTAIN;
        break;
    case VX_SUSTAIN:
        e->v += (s - e->v) * 0.05f;    /* follows the knob */
        break;
    case VX_RELEASE:
        e->v += (0.0f - e->v) * vx_coef(r, frames, sr);
        if (e->v < 1e-5f) {
            e->v = 0.0f;
            e->stage = VX_IDLE;
        }
        break;
    default:
        e->v = 0.0f;
        break;
    }
    return e->v;
}

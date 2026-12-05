/* SPDX-License-Identifier: GPL-3.0-only */
/* ACD-1's acid bass (see acid.h). */
#include "acid.h"
#include "vox.h"

/* the amp envelope's phases */
enum { AMP_IDLE, AMP_ATTACK, AMP_DECAY, AMP_RELEASE };

#define T_MEG_ATT 0.003f               /* the filter envelope's rise */
#define T_AMP_ATT 0.001f
#define T_AMP_DEC 2.5f                 /* the long fall of a held note */
#define T_AMP_REL 0.008f
#define T_SWEEP_UP 0.010f              /* the accent sweep: charged fast, drained slowly */
#define T_SWEEP_DOWN 0.180f
#define ACC_DECAY_MS 200.0f            /* an accented note's filter fall */
#define HP_HZ 35.0f

void acid_init(acid_t *v, float sr)
{
    v->cutoff = 0.35f;
    v->reso = 0.6f;
    v->envmod = 0.5f;
    v->decay = 0.3f;
    v->accent = 0.6f;
    v->drive = 0.0f;
    v->tone = 1.0f;
    v->level = 0.8f;
    v->tune = 0.0f;
    v->wave = ACID_SAW;
    v->slide_ms = 60.0f;
    v->sr = sr;
    v->pitch = v->pitch_to = 36.0f;
    v->phase = 0.0f;
    acid_kill(v);
}

void acid_kill(acid_t *v)
{
    v->gate = v->acc = 0;
    v->meg = 0.0f;
    v->meg_att = 1.0f;
    v->meg_k = 1.0f;
    v->amp = v->amp_to = 0.0f;
    v->amp_stage = AMP_IDLE;
    v->sweep = 0.0f;
    v->s1 = v->s2 = v->s3 = v->s4 = 0.0f;
    v->hp_s = v->tone_s = 0.0f;
    v->G = 0.1f;
    v->k = 0.0f;
    v->gcomp = 1.0f;
    v->ctl = 0;
    v->dphase = 0.0f;
}

static float amp_peak(const acid_t *v)
{
    return v->acc ? 1.0f + 1.0f * v->accent : 1.0f;   /* up to +6 dB */
}

void acid_note(acid_t *v, int note, int accent, int slide)
{
    float ms;
    if (note < 0)
        note = 0;
    if (note > 127)
        note = 127;
    v->acc = accent ? 1 : 0;
    v->pitch_to = (float)note;
    if (slide && v->gate) {
        /* tied: the pitch glides there and nothing is triggered; the accent still sets the level */
        v->amp_to = amp_peak(v);
        return;
    }
    v->pitch = v->pitch_to;
    v->gate = 1;
    /* the filter envelope: from the top, after a short rise */
    v->meg = 1.0f;
    v->meg_att = 0.0f;
    ms = v->acc ? ACC_DECAY_MS : 200.0f + v->decay * 2300.0f;
    v->meg_k = fm_expf(-(float)ACID_CTL * 4.6f / (ms * 0.001f * v->sr));   /* to 1% in ms */
    /* the amp envelope: up to the peak (from wherever it is: no click on a retrigger) */
    v->amp_to = amp_peak(v);
    v->amp_stage = AMP_ATTACK;
}

void acid_gate_off(acid_t *v)
{
    if (!v->gate)
        return;
    v->gate = 0;
    v->amp_to = 0.0f;
    v->amp_stage = AMP_RELEASE;
}

float acid_cutoff_hz(const acid_t *v)
{
    float e = v->meg * v->meg_att;
    /* the base falls a little as Env Mod rises (as on the classic), so the sweep opens from lower down */
    float oct = v->cutoff * 5.6f - v->envmod * 0.8f + v->envmod * e * 5.0f + v->sweep * 3.2f;
    float fc = 70.0f * fm_exp2f(oct);
    return fm_clampf(fc, 20.0f, 0.42f * v->sr);
}

/* every ACID_CTL frames: the envelopes, the pitch, the filter's coefficients. Returns the amp to reach by the
 * end of this control step. */
static float control(acid_t *v)
{
    float sr = v->sr, fc, g, e, target, amp;

    /* pitch: slide toward the note (a third of the slide time a time constant: there by the slide's time) */
    if (v->pitch != v->pitch_to) {
        v->pitch += (v->pitch_to - v->pitch) * vx_coef(v->slide_ms * 0.001f / 3.0f, ACID_CTL, sr);
        if (fm_fabsf(v->pitch_to - v->pitch) < 0.001f)
            v->pitch = v->pitch_to;
    }
    v->dphase = 440.0f * fm_exp2f((v->pitch + v->tune * 12.0f - 69.0f) * (1.0f / 12.0f)) / sr;
    if (v->dphase > 0.45f)
        v->dphase = 0.45f;

    /* the filter envelope */
    v->meg_att += (1.0f - v->meg_att) * vx_coef(T_MEG_ATT, ACID_CTL, sr);
    v->meg = fm_flush(v->meg * v->meg_k);
    e = v->meg * v->meg_att;

    /* the accent sweep */
    target = v->acc ? e * v->accent : 0.0f;
    if (target > v->sweep)
        v->sweep += (target - v->sweep) * vx_coef(T_SWEEP_UP, ACID_CTL, sr);
    else
        v->sweep += (target - v->sweep) * vx_coef(T_SWEEP_DOWN * (1.0f + v->reso), ACID_CTL, sr);
    v->sweep = fm_flush(v->sweep);

    /* the amp envelope */
    amp = v->amp;
    switch (v->amp_stage) {
    case AMP_ATTACK:
        amp += (v->amp_to - amp) * vx_coef(T_AMP_ATT, ACID_CTL, sr);
        if (amp > v->amp_to * 0.98f)
            v->amp_stage = AMP_DECAY;
        break;
    case AMP_DECAY:
        amp += (0.0f - amp) * vx_coef(T_AMP_DEC, ACID_CTL, sr);
        break;
    case AMP_RELEASE:
        amp += (0.0f - amp) * vx_coef(T_AMP_REL, ACID_CTL, sr);
        if (amp < 1e-5f) {
            amp = 0.0f;
            v->amp_stage = AMP_IDLE;
        }
        break;
    default:
        amp = 0.0f;
        break;
    }

    /* the filter */
    fc = acid_cutoff_hz(v);
    g = fm_tanf(FM_PI * fc / sr);
    v->G = g / (1.0f + g);
    v->k = 4.1f * fm_clampf(v->reso, 0.0f, 1.0f);
    v->gcomp = 1.0f + v->k * 0.55f;

    v->s1 = fm_flush(v->s1);
    v->s2 = fm_flush(v->s2);
    v->s3 = fm_flush(v->s3);
    v->s4 = fm_flush(v->s4);
    return amp;
}

void acid_render(acid_t *v, float *out, int n)
{
    float hp_a = vx_coef(1.0f / (FM_TWO_PI * HP_HZ), 1.0f, v->sr);
    float tone_a = vx_coef(1.0f / (FM_TWO_PI * 800.0f * fm_exp2f(v->tone * 4.3f)), 1.0f, v->sr);
    float drv = 1.0f + v->drive * 14.0f;
    float drv_norm = 1.0f / (1.0f + v->drive * 1.2f);
    float lvl = v->level * 0.42f;
    int sq = v->wave == ACID_SQUARE;
    while (n > 0) {
        float amp0 = v->amp, amp1, damp, G, G2, G3, G4, beta, k;
        int m, i;
        amp1 = control(v);
        v->amp = amp1;
        m = n < ACID_CTL ? n : ACID_CTL;
        damp = (amp1 - amp0) / (float)ACID_CTL;
        G = v->G;
        G2 = G * G;
        G3 = G2 * G;
        G4 = G2 * G2;
        beta = 1.0f - G;               /* 1 / (1 + g) */
        k = v->k;
        for (i = 0; i < m; i++) {
            float t = v->phase, dt = v->dphase, x, S, u, vv, y, z;
            /* the oscillator */
            if (sq) {
                float t2 = t + 0.5f;
                if (t2 >= 1.0f)
                    t2 -= 1.0f;
                x = (t < 0.5f ? 1.0f : -1.0f) + vx_blep(t, dt) - vx_blep(t2, dt);
                x *= 0.8f;
            } else {
                x = 2.0f * t - 1.0f - vx_blep(t, dt);
            }
            t += dt;
            if (t >= 1.0f)
                t -= 1.0f;
            v->phase = t;

            /* the ladder: solve the feedback, saturate the input, then the four stages */
            S = beta * (G3 * v->s1 + G2 * v->s2 + G * v->s3 + v->s4);
            u = vx_soft((x - k * S) / (1.0f + k * G4));
            vv = (u - v->s1) * G;  y = vv + v->s1;  v->s1 = y + vv;
            vv = (y - v->s2) * G;  y = vv + v->s2;  v->s2 = y + vv;
            vv = (y - v->s3) * G;  y = vv + v->s3;  v->s3 = y + vv;
            vv = (y - v->s4) * G;  y = vv + v->s4;  v->s4 = y + vv;
            y *= v->gcomp;

            /* the high-pass (no DC, less mud under the resonance) */
            v->hp_s += (y - v->hp_s) * hp_a;
            y -= v->hp_s;

            /* the drive and its tone */
            z = v->drive > 0.001f ? vx_soft(y * drv) * drv_norm * 1.6f : y;
            v->tone_s += (z - v->tone_s) * tone_a;

            amp0 += damp;
            out[i] += v->tone_s * amp0 * lvl;
        }
        v->tone_s = fm_flush(v->tone_s);
        v->hp_s = fm_flush(v->hp_s);
        out += m;
        n -= m;
    }
}

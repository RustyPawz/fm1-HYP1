/* SPDX-License-Identifier: GPL-3.0-only */
/* ACD-1's lead (see lead.h). */
#include "lead.h"

#define VIB_HZ 5.5f
#define VIB_DELAY 0.25f                /* seconds before the vibrato fades in */
#define VIB_FADE 0.4f
#define PWM_HZ 0.7f
#define LEGATO_GLIDE 0.05f             /* a slide's glide when the Glide knob is down */

void lead_init(lead_t *v, float sr)
{
    v->wave_a = VX_SAW;
    v->wave_b = LB_SAW;
    v->detune = 0.15f;
    v->pwm = 0.3f;
    v->cutoff = 0.55f;
    v->reso = 0.3f;
    v->env = 0.4f;
    v->decay = 0.4f;
    v->attack = 0.0f;
    v->dec = 0.4f;
    v->sustain = 0.7f;
    v->release = 0.25f;
    v->vibrato = 0.2f;
    v->glide = 0.0f;
    v->level = 0.7f;
    v->tune = 0.0f;
    v->sr = sr;
    v->pa = v->pb = v->ps = 0.0f;
    v->pitch = v->pitch_to = 60.0f;
    lead_kill(v);
}

void lead_kill(lead_t *v)
{
    v->gate = v->acc = 0;
    v->fenv = 0.0f;
    v->fenv_k = 1.0f;
    v->amp.v = 0.0f;
    v->amp.stage = VX_IDLE;
    v->amp_now = 0.0f;
    v->f.ic1 = v->f.ic2 = 0.0f;
    vx_svf_set(&v->f, 1000.0f, 0.0f, v->sr);
    v->lfo = 0.0f;
    v->vib_t = 0.0f;
    v->vib = 0.0f;
    v->duty = 0.5f;
    v->glide_s = 0.0f;
    v->da = v->db = 0.0f;
}

int lead_active(const lead_t *v)
{
    return v->amp.stage != VX_IDLE;
}

void lead_note(lead_t *v, int note, int accent, int legato)
{
    float g = v->glide * v->glide * 0.6f;          /* up to 0.6 s, finer at the bottom */
    if (note < 0)
        note = 0;
    if (note > 127)
        note = 127;
    v->pitch_to = (float)note;
    v->acc = accent ? 1 : 0;
    if (legato && v->gate) {
        v->glide_s = g > LEGATO_GLIDE ? g : LEGATO_GLIDE;
        return;
    }
    v->glide_s = g;
    if (g <= 0.0f || !lead_active(v))
        v->pitch = v->pitch_to;
    v->gate = 1;
    v->fenv = 1.0f;
    v->fenv_k = fm_expf(-(float)LEAD_CTL * 4.6f / (vx_time(v->decay, 0.03f, 3.0f) * v->sr));
    v->vib_t = 0.0f;
    vx_env_on(&v->amp);
}

void lead_gate_off(lead_t *v)
{
    v->gate = 0;
    vx_env_off(&v->amp);
}

/* every LEAD_CTL frames: pitch, LFOs, envelopes, the filter */
static float control(lead_t *v)
{
    float sr = v->sr, dt = (float)LEAD_CTL / sr, fade, pitch, fc, peak;

    if (v->pitch != v->pitch_to) {
        if (v->glide_s <= 0.0f)
            v->pitch = v->pitch_to;
        else
            v->pitch += (v->pitch_to - v->pitch) * vx_coef(v->glide_s / 3.0f, LEAD_CTL, sr);
        if (fm_fabsf(v->pitch - v->pitch_to) < 0.001f)
            v->pitch = v->pitch_to;
    }

    /* the vibrato, fading in */
    v->vib_t += dt;
    fade = fm_clampf((v->vib_t - VIB_DELAY) / VIB_FADE, 0.0f, 1.0f);
    {
        float ph = v->vib_t * VIB_HZ;
        v->vib = fm_sin_turns(ph - fm_floorf(ph)) * v->vibrato * 0.6f * fade;   /* up to 0.6 semitones */
    }

    /* the pulse width */
    v->lfo += PWM_HZ * dt;
    if (v->lfo >= 1.0f)
        v->lfo -= 1.0f;
    v->duty = 0.5f + 0.42f * v->pwm * fm_sin_turns(v->lfo);

    pitch = v->pitch + v->vib + v->tune * 12.0f;
    v->da = vx_dphase(pitch, sr);
    if (v->detune <= 0.5f)
        v->db = vx_dphase(pitch + v->detune * 0.5f, sr);                 /* up to 25 cents */
    else
        v->db = vx_dphase(pitch + (v->detune - 0.5f) * 48.0f, sr);       /* synced, up to two octaves up */

    /* the filter */
    v->fenv = fm_flush(v->fenv * v->fenv_k);
    fc = 40.0f * fm_exp2f(v->cutoff * 8.5f + v->env * v->fenv * (v->acc ? 6.0f : 4.5f) +
                          (v->pitch - 60.0f) * (0.5f / 12.0f));
    vx_svf_set(&v->f, fc, v->reso, sr);
    vx_svf_flush(&v->f);

    /* the amp */
    peak = v->acc ? 1.4f : 1.0f;
    return vx_env_step(&v->amp, vx_time(v->attack, 0.001f, 2.0f), vx_time(v->dec, 0.01f, 3.0f), v->sustain,
                       vx_time(v->release, 0.005f, 4.0f), LEAD_CTL, sr) * peak;
}

void lead_render(lead_t *v, float *out, int n)
{
    float lvl = v->level * 0.5f;
    int wa = v->wave_a, wb = v->wave_b;
    int sync = v->detune > 0.5f && wb != LB_OFF && wb != LB_SUB;
    while (n > 0) {
        float a0, a1, da;
        int k, j;
        if (v->amp.stage == VX_IDLE && v->amp_now == 0.0f) {
            /* silent: keep the phases still, nothing to add */
            control(v);
            k = n < LEAD_CTL ? n : LEAD_CTL;
            out += k;
            n -= k;
            continue;
        }
        a0 = v->amp_now;
        a1 = control(v);
        v->amp_now = a1;
        k = n < LEAD_CTL ? n : LEAD_CTL;
        da = (a1 - a0) / (float)LEAD_CTL;
        for (j = 0; j < k; j++) {
            float x, b = 0.0f, pa = v->pa;
            x = vx_osc(wa, pa, v->da, v->duty);
            pa += v->da;
            if (pa >= 1.0f) {
                pa -= 1.0f;
                if (sync)
                    v->pb = pa * (v->db / v->da);          /* B starts again with A */
            }
            v->pa = pa;
            switch (wb) {
            case LB_SAW:
                b = vx_osc(VX_SAW, v->pb, v->db, 0.5f);
                break;
            case LB_PULSE:
                b = vx_osc(VX_PULSE, v->pb, v->db, v->duty);
                break;
            case LB_TRI:
                b = vx_osc(VX_TRI, v->pb, v->db, 0.5f);
                break;
            case LB_SUB:
                b = vx_osc(VX_PULSE, v->ps, v->da * 0.5f, 0.5f);
                break;
            default:
                break;
            }
            v->pb = vx_wrap(v->pb + v->db);
            v->ps = vx_wrap(v->ps + v->da * 0.5f);
            x = wb == LB_OFF ? x * 1.1f : (x + b) * 0.62f;
            x = vx_soft(vx_svf_lp(&v->f, x) * 1.2f);
            a0 += da;
            *out++ += x * a0 * lvl;
        }
        n -= k;
    }
}

/* SPDX-License-Identifier: GPL-3.0-only */
/* ACD-1's pad (see pad.h). */
#include "pad.h"
#include <string.h>

#define CHORUS_HZ 0.45f
#define CHORUS_MID 0.009f              /* seconds: the taps' centre */
#define CHORUS_SWING 0.004f            /* and how far they move */

void pad_init(pad_t *p, float sr)
{
    memset(p, 0, sizeof *p);
    p->wave = VX_SAW;
    p->detune = 0.4f;
    p->octave = 0;
    p->chord = 0;
    p->cutoff = 0.5f;
    p->reso = 0.15f;
    p->lfo_depth = 0.25f;
    p->lfo_rate = 0.2f;
    p->attack = 0.55f;
    p->decay = 0.5f;
    p->sustain = 0.8f;
    p->release = 0.55f;
    p->chorus = 0.5f;
    p->level = 0.7f;
    p->sr = sr;
    pad_kill(p);
}

void pad_kill(pad_t *p)
{
    int i;
    for (i = 0; i < PAD_NVOICE; i++) {
        pad_voice_t *v = &p->v[i];
        v->note = -1;
        v->amp.v = 0.0f;
        v->amp.stage = VX_IDLE;
        v->amp_now = 0.0f;
        v->f.ic1 = v->f.ic2 = 0.0f;
        vx_svf_set(&v->f, 1000.0f, 0.0f, p->sr);
    }
    memset(p->line, 0, sizeof p->line);
}

int pad_active(const pad_t *p)
{
    int i, n = 0;
    for (i = 0; i < PAD_NVOICE; i++)
        n += p->v[i].amp.stage != VX_IDLE;
    return n;
}

void pad_note_on(pad_t *p, int note)
{
    int i, pick = -1;
    uint32_t oldest = 0xFFFFFFFFu;
    if (note < 0 || note > 127)
        return;
    /* the same note again: its own voice */
    for (i = 0; i < PAD_NVOICE && pick < 0; i++)
        if (p->v[i].note == note && p->v[i].amp.stage != VX_IDLE)
            pick = i;
    /* a free voice */
    for (i = 0; i < PAD_NVOICE && pick < 0; i++)
        if (p->v[i].amp.stage == VX_IDLE)
            pick = i;
    /* the oldest released, else the oldest */
    if (pick < 0)
        for (i = 0; i < PAD_NVOICE; i++)
            if (p->v[i].amp.stage == VX_RELEASE && p->v[i].age < oldest) {
                oldest = p->v[i].age;
                pick = i;
            }
    if (pick < 0)
        for (i = 0; i < PAD_NVOICE; i++)
            if (p->v[i].age < oldest) {
                oldest = p->v[i].age;
                pick = i;
            }
    {
        pad_voice_t *v = &p->v[pick];
        if (v->amp.stage == VX_IDLE) {
            v->p1 = 0.0f;
            v->p2 = 0.37f;             /* apart from the start: no phasey onset */
        }
        v->note = note;
        v->age = ++p->clock;
        vx_env_on(&v->amp);
    }
}

void pad_note_off(pad_t *p, int note)
{
    int i;
    for (i = 0; i < PAD_NVOICE; i++)
        if (p->v[i].note == note && p->v[i].amp.stage != VX_RELEASE)
            vx_env_off(&p->v[i].amp);
}

void pad_all_off(pad_t *p)
{
    int i;
    for (i = 0; i < PAD_NVOICE; i++)
        vx_env_off(&p->v[i].amp);
}

void pad_render(pad_t *p, float *l, float *r, int n)
{
    float sr = p->sr, lvl = p->level * 0.16f;
    float a = vx_time(p->attack, 0.002f, 4.0f), d = vx_time(p->decay, 0.02f, 5.0f);
    float rel = vx_time(p->release, 0.01f, 6.0f), s = p->sustain;
    float spread = p->detune * 0.15f;  /* each oscillator this many semitones off the note */
    float shift = 12.0f * (float)p->octave + p->tune * 12.0f;
    float c = fm_clampf(p->chorus, 0.0f, 1.0f);
    float lfo_hz = vx_time(p->lfo_rate, 0.05f, 6.0f);
    float cl_step = CHORUS_HZ / sr, mid = CHORUS_MID * sr, swing = CHORUS_SWING * sr;
    while (n > 0) {
        int k = n < PAD_CTL ? n : PAD_CTL, i, j;
        float mono[PAD_CTL];
        float lfo_v;
        for (j = 0; j < k; j++)
            mono[j] = 0.0f;
        /* the control step: the LFO, then each voice's filter, pitch and envelope */
        p->lfo += lfo_hz * (float)PAD_CTL / sr;
        if (p->lfo >= 1.0f)
            p->lfo -= 1.0f;
        lfo_v = fm_sin_turns(p->lfo);
        for (i = 0; i < PAD_NVOICE; i++) {
            pad_voice_t *v = &p->v[i];
            float a0, a1, da, note;
            if (v->amp.stage == VX_IDLE && v->amp_now == 0.0f)
                continue;
            note = (float)v->note + shift;
            v->d1 = vx_dphase(note - spread, sr);
            v->d2 = vx_dphase(note + spread, sr);
            vx_svf_set(&v->f, 50.0f * fm_exp2f(p->cutoff * 8.0f + p->lfo_depth * lfo_v * 2.5f +
                                                (note - 60.0f) * (0.3f / 12.0f)),
                       p->reso * 0.8f, sr);          /* a pad rings no further than this */
            vx_svf_flush(&v->f);
            a0 = v->amp_now;
            a1 = vx_env_step(&v->amp, a, d, s, rel, PAD_CTL, sr);
            v->amp_now = a1;
            da = (a1 - a0) / (float)PAD_CTL;
            for (j = 0; j < k; j++) {
                float x = vx_osc(p->wave, v->p1, v->d1, 0.5f) + vx_osc(p->wave, v->p2, v->d2, 0.5f);
                v->p1 = vx_wrap(v->p1 + v->d1);
                v->p2 = vx_wrap(v->p2 + v->d2);
                a0 += da;
                mono[j] += vx_svf_lp(&v->f, x) * a0;
            }
        }
        /* the chorus: two taps swinging in quadrature, left and right */
        for (j = 0; j < k; j++) {
            float x = vx_soft(mono[j] * lvl), tl, tr, ph, dl, dr, fl, fr;
            int il, ir;
            p->line[p->w] = x;
            p->cl += cl_step;
            if (p->cl >= 1.0f)
                p->cl -= 1.0f;
            ph = p->cl;
            dl = mid + swing * fm_sin_turns(ph);
            dr = mid + swing * fm_sin_turns(ph + 0.25f);
            il = (int)dl;
            ir = (int)dr;
            fl = dl - (float)il;
            fr = dr - (float)ir;
            tl = p->line[(p->w - il) & (PAD_CHORUS - 1)] * (1.0f - fl) +
                 p->line[(p->w - il - 1) & (PAD_CHORUS - 1)] * fl;
            tr = p->line[(p->w - ir) & (PAD_CHORUS - 1)] * (1.0f - fr) +
                 p->line[(p->w - ir - 1) & (PAD_CHORUS - 1)] * fr;
            p->w = (p->w + 1) & (PAD_CHORUS - 1);
            *l++ += x * (1.0f - 0.5f * c) + tl * c * 0.7f;
            *r++ += x * (1.0f - 0.5f * c) + tr * c * 0.7f;
        }
        n -= k;
    }
}

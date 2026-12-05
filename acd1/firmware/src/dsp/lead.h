/* SPDX-License-Identifier: GPL-3.0-only */
/* ACD-1's lead: one monophonic synth voice.
 *
 *   OSC     two oscillators. A: saw, pulse or triangle. B: off, saw, pulse, triangle, or a square an octave
 *           under A (sub). Detune / Sync: up to half way, B detuned up to 25 cents; past half, B hard-synced
 *           to A and tuned up to two octaves above it (the sync lead). PWM: how far a slow LFO sweeps the
 *           pulses' width.
 *   FILTER  a resonant state-variable low-pass (12 dB), tracking the keys by half; its own envelope (a fast
 *           rise and the Decay knob's fall) opening it by Env.
 *   AMP     an ADSR.
 *   MOD     vibrato (fading in after the note starts), glide (portamento, on every note when it's up; a slide
 *           or a legato note glides even at 0, quickly).
 *   ACCENT  louder and brighter.
 *
 * Knobs 0..1 (the waves are numbers); set them any time. Float only, no libm. */
#pragma once
#include "vox.h"

#define LEAD_CTL 8

enum { LB_OFF, LB_SAW, LB_PULSE, LB_TRI, LB_SUB, LB_NWAVE };

typedef struct {
    /* the knobs */
    int wave_a;                        /* VX_SAW, VX_PULSE, VX_TRI */
    int wave_b;                        /* LB_* */
    float detune, pwm;                 /* the Osc page (with the waves) */
    float cutoff, reso, env, decay;    /* the Filter page */
    float attack, dec, sustain, release;   /* the Amp page */
    float vibrato, glide, level;       /* the Mod page (and the level) */
    float tune;                        /* -1..1: +-12 semitones */

    /* state */
    float sr;
    float pa, pb, ps;                  /* the phases: A, B, the sub */
    float da, db;                      /* their steps this control step */
    float pitch, pitch_to, glide_s;    /* MIDI notes; the glide's time now (seconds) */
    int gate, acc;
    float fenv, fenv_k;                /* the filter envelope and its fall a control step */
    vx_env_t amp;
    float amp_now;                     /* the amp reached at the last control step (ramped between) */
    vx_svf_t f;
    float lfo, vib_t;                  /* the PWM LFO's phase; seconds since the note began */
    float vib;                         /* the vibrato now, semitones */
    float duty;
} lead_t;

void lead_init(lead_t *v, float sr);
/* a note on: legato (a slide, or a key while another is held) glides there without triggering again */
void lead_note(lead_t *v, int note, int accent, int legato);
void lead_gate_off(lead_t *v);
void lead_kill(lead_t *v);
void lead_render(lead_t *v, float *out, int n);   /* adds n mono frames */
int lead_active(const lead_t *v);      /* 1: sounding */

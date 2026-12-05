/* SPDX-License-Identifier: GPL-3.0-only */
/* ACD-1's pad: up to four notes, each two detuned oscillators through its own filter and ADSR, then a stereo
 * chorus.
 *
 *   OSC     a wave (saw, pulse, triangle) for both oscillators, Detune spreading them (up to 30 cents
 *           apart), Octave (-1, 0, +1), Chord: what one key plays (as played, or a chord on it).
 *   FILTER  a resonant state-variable low-pass, tracking the keys a little, swept by a slow LFO (Depth, Rate).
 *   AMP     an ADSR a note.
 *   SPACE   the chorus (its depth, two taps in quadrature, left and right; 0: dry and mono), the level.
 *
 * A fifth note takes a released note's voice, else the oldest. Float only, no libm. */
#pragma once
#include "vox.h"

#define PAD_CTL 8
#define PAD_NVOICE 4
#define PAD_CHORUS 1024                /* the chorus line: 23 ms at 44.1 kHz */

typedef struct {
    int note;                          /* -1 free */
    float p1, p2;                      /* the phases */
    float d1, d2;
    vx_env_t amp;
    float amp_now;
    vx_svf_t f;
    uint32_t age;                      /* when it started (for stealing) */
} pad_voice_t;

typedef struct {
    /* the knobs */
    int wave;                          /* VX_SAW, VX_PULSE, VX_TRI */
    float detune;
    int octave;                        /* -1, 0, 1 */
    int chord;                         /* 0 as played, else a chord (acdseq.h's CH_*) on each key */
    float cutoff, reso, lfo_depth, lfo_rate;   /* the Filter page */
    float attack, decay, sustain, release;     /* the Amp page */
    float chorus, level;               /* the Space page (its sends are the engine's) */
    float tune;                        /* -1..1: +-12 semitones */

    /* state */
    float sr;
    pad_voice_t v[PAD_NVOICE];
    uint32_t clock;
    float lfo;                         /* the filter LFO's phase */
    float cl;                          /* the chorus LFO's phase */
    float line[PAD_CHORUS];
    int w;                             /* the chorus line's write place */
} pad_t;

void pad_init(pad_t *p, float sr);
void pad_note_on(pad_t *p, int note);
void pad_note_off(pad_t *p, int note);
void pad_all_off(pad_t *p);            /* every note released */
void pad_kill(pad_t *p);               /* silent at once */
void pad_render(pad_t *p, float *l, float *r, int n);   /* adds n frames to left and right */
int pad_active(const pad_t *p);        /* the voices sounding */

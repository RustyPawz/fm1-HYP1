/* SPDX-License-Identifier: GPL-3.0-only */
/* ACD-1's acid bass: one monophonic voice in the 303 manner.
 *
 *   OSC     a band-limited saw or square (polyBLEP), tuned +-12 semitones, slid at a fixed time between notes
 *           a step marks Slide (the envelopes are not triggered again: the note is tied into the next).
 *   FILTER  a four-pole resonant ladder (zero-delay feedback, a tanh at its input), resonance up to the edge of
 *           ringing; its cutoff swept by the filter envelope (Env Mod) and by the accent sweep.
 *   ENVS    the filter envelope: a short rise, then the Decay knob's fall (an accented note always falls fast).
 *           The amp envelope: a fast rise, a long fall while the gate is held, a short release when it lets go.
 *   ACCENT  louder, a fast filter fall, and the sweep: a capacitor charged by the filter envelope on accented
 *           notes that drains slowly, so accents close together push the cutoff higher and higher.
 *   DRIVE   after the filter: a tanh with a gain, then a tone (a one-pole low-pass), then the level.
 *
 * Float only, no libm (fastmath.h). The control values (envelopes, cutoff, pitch) move every ACID_CTL frames;
 * the oscillator and filter run every frame. Knobs are 0..1 (Tune -1..1). Not thread-safe: the render owns it. */
#pragma once
#include <stdint.h>

#define ACID_CTL 8                     /* frames a control step */

enum { ACID_SAW, ACID_SQUARE };

typedef struct {
    /* the knobs, 0..1 (set them any time; they take effect at the next control step) */
    float cutoff, reso, envmod, decay; /* the Filter page */
    float accent, drive, tone, level;  /* the Drive page */
    float tune;                        /* -1..1: +-12 semitones */
    int wave;                          /* ACID_SAW, ACID_SQUARE */
    float slide_ms;                    /* the slide's time (60 ms as the classic) */

    /* state */
    float sr;
    float phase, dphase;
    float pitch, pitch_to;             /* MIDI note numbers, slid */
    int gate, acc;                     /* the gate held; this note accented */
    float meg, meg_k;                  /* the filter envelope and its per-frame fall */
    float meg_att;                     /* its rise (0..1, the short attack) */
    float amp, amp_to;                 /* the amp envelope */
    int amp_stage;                     /* its phase */
    float sweep;                       /* the accent sweep's capacitor */
    float s1, s2, s3, s4;              /* the ladder's states */
    float G, k, gcomp;                 /* this control step's filter coefficient, feedback, makeup gain */
    float hp_s;                        /* the DC / sub high-pass after the ladder */
    float tone_s;                      /* the tone low-pass */
    int ctl;                           /* frames left in this control step */
} acid_t;

void acid_init(acid_t *v, float sr);
/* a note on (MIDI 0..127). slide: glide into it from the note held, without triggering the envelopes again
 * (only while a note is still held; otherwise an ordinary note). accent: 0 or 1. */
void acid_note(acid_t *v, int note, int accent, int slide);
void acid_gate_off(acid_t *v);         /* the note lets go (the amp envelope releases; the filter's runs on) */
void acid_kill(acid_t *v);             /* silence at once, state cleared */
/* render n mono frames, added to out (scaled by the level) */
void acid_render(acid_t *v, float *out, int n);
/* the cutoff now, in Hz (for tests and the screen's filter curve) */
float acid_cutoff_hz(const acid_t *v);

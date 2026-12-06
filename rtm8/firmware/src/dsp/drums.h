/* SPDX-License-Identifier: GPL-3.0-only */
/* RTM-8's drums: six analog-style drum voices, each with three models (the classic boxes' characters:
 * a deep, long one; a punchy, driven one; a small, tight one), all synthesised, no samples.
 *
 *   KICK    a sine whose pitch falls fast to its note, a click, a long or short fall; Tone: its drive, its
 *           click, or its sweep (by model)
 *   SNARE   two tuned bodies and noise through a filter; Tone: the snappy (how much noise)
 *   C. HAT  six square oscillators at metallic ratios and noise, band-passed high; closing the open hat
 *   O. HAT  the same, longer; Tone: the filter's brightness (both hats)
 *   CLAP    filtered noise in bursts, then a tail; Tone: the band's height
 *   PERC    a tom (falling sine), a rim shot (two short tones and a click) or a cowbell (two squares, band-passed)
 *
 * Every lane has Model (0..2), Tune (-1..1: about an octave each way), Decay, Tone and Level (0..1). A hit has a
 * velocity (0..1: the accent's, 1). dr_render() adds each sounding lane into the dry mix (panned) and the
 * delay and reverb sends (each lane's own amounts). Float only, no libm. Not thread-safe: the render owns it. */
#pragma once
#include <stdint.h>

#define DR_NLANE 6
#define DR_NMODEL 3
enum { DR_BD, DR_SD, DR_CH, DR_OH, DR_CP, DR_PC };
enum { DR_MODEL_DEEP, DR_MODEL_PUNCH, DR_MODEL_TIGHT };

typedef struct {
    float a1, a2, a3, k, ic1, ic2;     /* a TPT state-variable filter: band and high pass */
} dr_svf_t;

typedef struct {
    /* the knobs (set any time; the next hit takes them, Level and the sends at once) */
    int model;
    float tune, decay, tone, level;
    float pan_l, pan_r, send_d, send_r;
    /* state */
    int on;
    float vel;
    float amp, adec;                   /* the main envelope and its per-frame fall */
    float amp2, adec2;                 /* a second (a snare's body, a burst, a cowbell's first fall) */
    float ph, ph2, inc, inc2;          /* oscillators */
    float penv, pdec, sweep;           /* the pitch envelope: its value, fall, depth */
    float click;                       /* a click's envelope */
    uint32_t t;                        /* frames since the hit */
    int bursts;                        /* a clap: bursts still to come */
    uint32_t gap;                      /* a clap: frames between bursts */
    float m[6];                        /* a hat's six oscillators */
    float mix;                         /* noise against tone */
    float drive;
    dr_svf_t f;
    float lp;                          /* a one-pole */
} dr_lane_t;

typedef struct {
    float sr;
    dr_lane_t l[DR_NLANE];
    uint32_t noise;
    float glow[DR_NLANE];              /* 1 at a hit, falling (the screen's) */
    float duck;                        /* the kick's envelope, for the sidechain: 1 at a hit, falling */
} dr_t;

void dr_init(dr_t *d, float sr);
void dr_hit(dr_t *d, int lane, float vel);
void dr_kill(dr_t *d);
/* n frames added to the mix and the sends (each n floats) */
void dr_render(dr_t *d, int n, float *l, float *r, float *sd, float *sr_);
extern const char *const DR_LANE_NAME[DR_NLANE];       /* "Kick", ... */
extern const char *const DR_LANE_SHORT[DR_NLANE];      /* "BD", ... */
extern const char *const DR_MODEL_NAME[DR_NLANE][DR_NMODEL];

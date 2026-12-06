/* SPDX-License-Identifier: GPL-3.0-only */
/* The instrument: RTM-8, a drum and bass box (a RedtailWorks fork of ACD-1, itself from AMB-1 by way of HYP-1 and
 * BIT-1; the file keeps ACD-1's name and ac_ prefix so the app, the simulator and the emulator stay as they were).
 *
 *   DRUMS     drums.c: kick, snare, closed and open hat, clap, perc; three models each, all synthesised.
 *   BASS      acid.c (ACD-1's): saw or square, the resonant ladder, accent, slide, drive.
 *   SEQUENCER rtseq.c: sixteen patterns of up to 32 steps (six drum tracks, an accent track, the bass line),
 *             sub-steps and probability, picked live, chained; mutes, a fill, a step loop.
 *   SPACE     a tempo-synced ping-pong delay and Dattorro's plate (AMB-1's), each track's sends; the kick ducks the
 *             rest (Sidechain); then the master drive and a DJ filter.
 *
 * A SET is everything for a jam: the patterns (rs_set_t) and the sounds (the parameters). Parameters go through
 * the command queue: ac_render() runs in the audio interrupt and drains the commands at the start of a block.
 * The patterns are edited in place by the main loop; the render reads them (a torn read is one step, and
 * harmless). State marked (UI) is written by the render and only read elsewhere. Float only, no libm. */
#pragma once
#include <stdint.h>
#include "rtseq.h"

#define AC_SR 44100.0f
#define AC_NSET 5                      /* sets saved */

/* each drum track's eight: P_D(track, DK_*); its first four on the knobs, the second with SEL */
enum { DK_TUNE, DK_DECAY, DK_TONE, DK_LEVEL, DK_MODEL, DK_DELAY, DK_VERB, DK_PAN, AC_NDK };

enum {
    /* the set's: the groove, the space, the master */
    P_TEMPO, P_ACCENT, P_SIDE, P_DRIVE, P_DJ, P_DLY_T, P_DLY_FB, P_DLY_TONE, P_VERB, P_ROOT,
    /* the drums */
    P_DRUM,
    /* the bass */
    P_B_CUT = P_DRUM + AC_NDK * RS_NDRUM, P_B_RES, P_B_ENV, P_B_DEC, P_B_ACC, P_B_DRV, P_B_TUNE, P_B_SLIDE,
    P_B_WAVE, P_B_LVL, P_B_DLY, P_B_VERB, P_B_PAN, P_B_TONE,
    P_NSET,                                        /* the parameters a set keeps */
    /* the device's (saved in the project) */
    P_TUNE = P_NSET, P_SYNC, P_MIDI, P_MCH, P_THEME, P_LEDS, P_DUO,
    P_NPARAMS
};
#define P_D(t, k) (P_DRUM + AC_NDK * (t) + (k))

#define AC_NTHEMES 5
enum { TH_YELLOW, TH_GREEN, TH_PURPLE, TH_BLUE, TH_RED };
enum { AC_MIDI_OFF, AC_MIDI_NOTES, AC_MIDI_CLOCK, AC_MIDI_BOTH };   /* P_MIDI: what goes out */

/* DUO: two boxes (RTM-8 and ACD-1) played together over MIDI (a computer between them, a USB-MIDI host into the
 * other's TRS jack, or two emulators). The LEAD sends its clock, START and STOP, and these on channel 15, and no
 * notes (they would play the other's voices); the FOLLOW follows the clock whatever Sync says, and these: */
enum { AC_DUO_OFF, AC_DUO_LEAD, AC_DUO_FOLLOW };   /* P_DUO */
#define AC_DUO_CH 14u                  /* channel 15 */
#define AC_DUO_ME 2                    /* this box in CC_HELLO: 1 ACD-1, 2 RTM-8 */
enum {
    AC_CC_HELLO = 20,                  /* who leads (1 ACD-1, 2 RTM-8), about once a second */
    AC_CC_ROOT = 21,                   /* the key's root, 0..11 */
    AC_CC_SECTION = 22,                /* the pattern / bank picked, 0..15 (+64: on the next step, not the bar's end) */
    AC_CC_FILL = 23,                   /* a fill held (127) or let go (0) */
};

typedef struct {
    const char *name;
    int16_t lo, hi, def;
} ac_param_t;
const ac_param_t *ac_param_info(int i);
void ac_param_text(int i, int v, char *buf);   /* the value as the screen shows it (16 bytes) */
extern const char *const AC_TRACK_NAME[RS_NTRACK];    /* "Kick" .. "Bass", "Accent" */
extern const char *const AC_TRACK_SHORT[RS_NTRACK];   /* "BD" .. "BS", "AC" */
extern const char *const AC_THEME_NAME[AC_NTHEMES];
extern const char *const AC_NOTE_NAME[12];

/* THE KNOB BANKS: each track's, four knobs each (bank 0 on the knobs, bank 1 with SEL held, bank 2 on the Sound
 * page); the accent track's are the master's. -1: no knob. */
#define AC_NBANK 3
int ac_banks(int track);
const char *ac_bank_name(int track, int bank);
int ac_bank_param(int track, int bank, int knob);

/* a set, as saved (one flash object: PLAT_STORE_MAX at most) */
#define AC_SET_MAGIC 0x534D5452u               /* "RTMS" */
#define AC_SET_FORMAT 1u
typedef struct {
    uint32_t magic;
    uint16_t format, rsv;
    char name[16];
    int16_t par[P_NSET];
    rs_set_t seq;
} ac_set_t;
extern ac_set_t ac_set;                        /* the set playing (and being edited) */
int ac_set_valid(const ac_set_t *s);           /* 1: every value in range */
void ac_set_recipe(int i, ac_set_t *s);        /* set i as it comes */
const char *ac_set_title(int i);

/* commands (main loop -> render) */
void ac_init(void);
void ac_set_param(int param, int value);
void ac_reload(void);                          /* the set changed under the engine (loaded): every value again */
void ac_play(void);                            /* from the pattern's first step */
void ac_stop(void);
void ac_hit(int track, int vel);               /* a drum now (a key, a pad); vel 1..127 */
void ac_key(int note, int on);                 /* a key for the bass */
void ac_pick(int pat, int now);
void ac_chain(int on);
void ac_mute(int track, int on);
void ac_fill(int on);
void ac_loop(int from, int len);               /* len 0: the loop off */
void ac_panic(void);
void ac_remote(int on);                        /* remote: silent and no MIDI out (1), or back (0) */
void ac_duo(int cc, int value);                /* DUO LEAD: a message to the other box (channel 15) */
void ac_heat(int heat);                        /* the game: 0..100 opens the bass's filter (not saved) */
/* MIDI clock in: with SYNC on, the sequencer follows it while it comes (24 a beat); START plays from the top,
 * CONTINUE carries on, STOP stops. Without it (or SYNC off), its own tempo. */
enum { AC_CLK_TICK, AC_CLK_START, AC_CLK_CONTINUE, AC_CLK_STOP };
void ac_clock(int msg);
/* a MIDI message in: notes on channel 10 play the drums (36 kick, 38 snare, 42 / 46 hats, 39 clap, the perc on
 * 37, 45 or 56); notes on the bass's channel (Channel) play the bass */
void ac_midi_in(uint32_t st, uint32_t d1, uint32_t d2);

/* the render (audio ISR): n stereo frames, 24-bit in int32; gain Q12 (the MASTER pot) */
void ac_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12);
/* MIDI out, from the render: the app sends it (USB); status, data 1, data 2 */
void ac_midi_out(uint32_t st, uint32_t d1, uint32_t d2);

/* state for the screen (UI) */
extern rs_t ac_rs;                             /* the sequencer: the pattern, the step, the queue, the chain */
extern volatile uint8_t ac_playing, ac_ext;
extern volatile float ac_bpm;                  /* the tempo now: the clock's while it comes, else TEMPO */
extern volatile float ac_level[RS_NTRACK];     /* how loud each track is now, about 0..1 (the accent: the master) */
extern volatile float ac_glow[RS_NTRACK];      /* 1 when a track just played, falling */
extern volatile uint8_t ac_note;               /* the bass's last note */
extern volatile uint32_t ac_notes;             /* hits and notes since start (for tests) */
extern volatile uint32_t ac_ticks;             /* sequencer ticks since start */
float ac_cutoff_hz(void);                      /* the bass's cutoff now (the screen's filter curve) */
/* DUO FOLLOW: what the lead last said, and a count of each message (the screen acts when it moves) */
extern volatile uint8_t ac_duo_peer, ac_duo_root, ac_duo_section, ac_duo_fill;
extern volatile uint32_t ac_duo_heard, ac_duo_sections, ac_duo_fills;

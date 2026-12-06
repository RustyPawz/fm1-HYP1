/* SPDX-License-Identifier: GPL-3.0-only */
/* The instrument: ACD-1, a live acid box (a RedtailWorks fork of AMB-1, by way of HYP-1 and BIT-1).
 *
 *   VOICES    the acid bass (acid.c), the lead (lead.c), the pad (pad.c, four notes and a chorus).
 *   SEQUENCER acdseq.c: each voice a 16-step sequencer of ten banks, picked live, chained, linked; octave
 *             shifts, transpose, sequence off (the keys play the voice), mute.
 *   KEYS      a voice whose sequence is off, or set to Play over, plays from the keys (and MIDI in, on its
 *             channel): mono with last-note priority and legato glides for the bass and the lead, the pad's
 *             Chord knob turning a key into a chord. With the sequence on and Keys at Transpose, a key
 *             transposes the sequence instead.
 *   SPACE     a tempo-synced ping-pong delay and Dattorro's plate (AMB-1's), each voice's sends to them; then
 *             the master drive and a DJ filter (one knob: low-pass to the left, high-pass to the right).
 *
 * A SET is everything for a jam: the sequences (sq_set_t) and the sounds (the parameters). Parameters go
 * through the command queue like every RedtailWorks instrument: ac_render() runs in the audio interrupt and
 * drains the commands at the start of a block. The set's sequences (steps, chains, links) are edited in place
 * by the main loop; the render reads them (a torn read is one step, and harmless). State marked (UI) is
 * written by the render and only read elsewhere. Float only, no libm. */
#pragma once
#include <stdint.h>
#include "acdseq.h"

#define AC_SR 44100.0f
#define AC_NSET 5                      /* sets saved */

/* each voice's own four: P_V(v, VK_*) */
enum { VK_DELAY, VK_VERB, VK_PAN, VK_KEYS, AC_NVK };

enum {
    /* the set's: the groove and the space */
    P_TEMPO, P_SWING, P_ROOT, P_SCALE,
    P_DLY_T, P_DLY_FB, P_DLY_TONE, P_VERB,
    P_DRIVE, P_DJ,
    /* the bass */
    P_B_CUT, P_B_RES, P_B_ENV, P_B_DEC, P_B_ACC, P_B_DRV, P_B_TONE, P_B_LVL, P_B_WAVE, P_B_TUNE, P_B_SLIDE,
    /* the lead */
    P_L_WA, P_L_WB, P_L_DET, P_L_PWM, P_L_CUT, P_L_RES, P_L_ENV, P_L_DEC, P_L_A, P_L_D, P_L_S, P_L_R,
    P_L_VIB, P_L_GLIDE, P_L_TUNE, P_L_LVL,
    /* the pad */
    P_P_WAVE, P_P_DET, P_P_OCT, P_P_CHORD, P_P_CUT, P_P_RES, P_P_LFOD, P_P_LFOR, P_P_A, P_P_D, P_P_S, P_P_R,
    P_P_CHO, P_P_LVL, P_P_TUNE,
    /* each voice's sends, pan and keys */
    P_VOX,
    P_NSET = P_VOX + AC_NVK * SQ_NVOICE,           /* the parameters a set keeps */
    /* the device's (saved in the project) */
    P_TUNE = P_NSET, P_SYNC, P_MIDI, P_MCH, P_THEME, P_LEDS, P_DUO,
    P_NPARAMS
};
#define P_V(v, k) (P_VOX + AC_NVK * (v) + (k))

#define AC_NTHEMES 5
enum { TH_YELLOW, TH_GREEN, TH_PURPLE, TH_BLUE, TH_RED };
enum { AC_MIDI_OFF, AC_MIDI_NOTES, AC_MIDI_CLOCK, AC_MIDI_BOTH };   /* P_MIDI: what goes out */

/* DUO: two boxes (ACD-1 and RTM-8) played together over MIDI (a computer between them, a USB-MIDI host into the
 * other's TRS jack, or two emulators). The LEAD sends its clock, START and STOP, and these on channel 15, and no
 * notes (they would play the other's voices); the FOLLOW follows the clock whatever Sync says, and these: */
enum { AC_DUO_OFF, AC_DUO_LEAD, AC_DUO_FOLLOW };   /* P_DUO */
#define AC_DUO_CH 14u                  /* channel 15 */
#define AC_DUO_ME 1                    /* this box in CC_HELLO: 1 ACD-1, 2 RTM-8 */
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
extern const char *const AC_VOICE_NAME[SQ_NVOICE];
extern const char *const AC_THEME_NAME[AC_NTHEMES];
extern const char *const AC_NOTE_NAME[12];

/* THE PAGES: each voice's sound pages (ENV, then ENV again), and the Space pages, four knobs each; a knob -1 is
 * empty. ac_pages(v): how many voice v has (v = -1: the Space pages). */
#define AC_NPAGE_MAX 5
int ac_pages(int v);
const char *ac_page_name(int v, int page);
int ac_page_param(int v, int page, int knob);

/* a set, as saved (one flash object: PLAT_STORE_MAX at most) */
#define AC_SET_MAGIC 0x53444341u               /* "ACDS" */
#define AC_SET_FORMAT 1u
typedef struct {
    uint32_t magic;
    uint16_t format, rsv;
    char name[16];
    int16_t par[P_NSET];
    sq_set_t seq;
} ac_set_t;
extern ac_set_t ac_set;                        /* the set playing (and being edited) */
int ac_set_valid(const ac_set_t *s);           /* 1: every value in range */
void ac_set_recipe(int i, ac_set_t *s);        /* set i as it comes */
const char *ac_set_title(int i);

/* commands (main loop -> render) */
void ac_init(void);
void ac_set_param(int param, int value);
void ac_reload(void);                          /* the set changed under the engine (loaded): every value again */
void ac_play(void);                            /* from every voice's first step */
void ac_stop(void);
void ac_key(int voice, int note, int on);      /* a key (or a note in) for a voice */
void ac_pick(int voice, int bank, int now, int alone);
void ac_chain(int voice, int on);
void ac_octave(int voice, int oct);            /* -2..2 */
void ac_seq(int voice, int on);
void ac_mute(int voice, int on);
void ac_panic(void);
void ac_remote(int on);                        /* remote: silent and no MIDI out (1), or back (0) */
void ac_duo(int cc, int value);                /* DUO LEAD: a message to the other box (channel 15) */
void ac_heat(int heat);                        /* the game: 0..100 opens the bass's filter (not saved) */
/* MIDI clock in: with SYNC on, the sequencer follows it while it comes (24 a beat); START plays from the top,
 * CONTINUE carries on, STOP stops. Without it (or SYNC off), its own tempo. */
enum { AC_CLK_TICK, AC_CLK_START, AC_CLK_CONTINUE, AC_CLK_STOP };
void ac_clock(int msg);
/* a MIDI message in (status, data 1, data 2): notes on a voice's channel (MCH + voice) play it, as its keys */
void ac_midi_in(uint32_t st, uint32_t d1, uint32_t d2);

/* the render (audio ISR): n stereo frames, 24-bit in int32; gain Q12 (the MASTER pot) */
void ac_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12);
/* MIDI out, from the render: the app sends it (USB); status, data 1, data 2 */
void ac_midi_out(uint32_t st, uint32_t d1, uint32_t d2);

/* state for the screen (UI) */
extern sq_t ac_sq;                             /* the sequencer: each voice's bank, step, queue, chain, octave */
extern volatile uint8_t ac_playing, ac_ext;
extern volatile float ac_bpm;                  /* the tempo now: the clock's while it comes, else TEMPO */
extern volatile float ac_level[SQ_NVOICE];     /* how loud each voice is now, about 0..1 */
extern volatile float ac_glow[SQ_NVOICE];      /* 1 when a voice just played a note, falling */
extern volatile uint8_t ac_note[SQ_NVOICE];    /* each voice's last note */
extern volatile uint32_t ac_notes;             /* notes since start (for tests) */
extern volatile uint32_t ac_ticks;             /* sequencer ticks since start */
float ac_cutoff_hz(void);                      /* the bass's cutoff now (the screen's filter curve) */
/* DUO FOLLOW: what the lead last said, and a count of each message (the screen acts when it moves) */
extern volatile uint8_t ac_duo_peer, ac_duo_root, ac_duo_section, ac_duo_fill;
extern volatile uint32_t ac_duo_heard, ac_duo_sections, ac_duo_fills;

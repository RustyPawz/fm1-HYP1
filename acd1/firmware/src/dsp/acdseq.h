/* SPDX-License-Identifier: GPL-3.0-only */
/* ACD-1's sequencer: three voices (bass, lead, pad), each a 16-step sequencer with ten banks.
 *
 *   STEP    a note, a gate (rest, note, tie), flags (accent, slide, octave up / down) and, on the pad, a chord.
 *           A note's gate is held half a step; a step marked Slide holds it into the next note, which glides
 *           (the voice is told so and triggers nothing again); a Tie holds the note before it.
 *   BANK    16 steps, a length (1..16: odd lengths run against the other voices) and a time (1/16, 1/16
 *           triplet, 1/8, 1/32). Ten a voice.
 *   PICK    a bank picked while it plays is queued to the end of the bank playing (or, "now", lands on the next
 *           step). Picking by hand pauses the voice's chain (and, linked, its group's).
 *   CHAIN   up to 16 entries a voice (a bank, played 1..8 times), on or off.
 *   LINK    voices in one link group (A or B) change bank together: one goes to bank b, each other goes to its
 *           map's bank for b (by default b too), all from their first step at once. A chain on a linked voice
 *           drives its group (the first voice of the group whose chain is on; the others' chains wait).
 *   LIVE    an octave shift (-2..+2) landing on the voice's next step; a transpose (from the keys); the
 *           sequence off (at once: the keys play the voice) or on again (from the bank's first step); a mute.
 *
 * Time is in ticks, SQ_PPQN a beat: the engine calls sq_tick() as its clock (or MIDI clock) runs. Events come
 * out through the callback, in order, during sq_tick() and the calls that change things. No floats. */
#pragma once
#include <stdint.h>

#define SQ_NVOICE 3
#define SQ_NBANK 10
#define SQ_NSTEP 16
#define SQ_NCHAIN 16
#define SQ_PPQN 96                     /* ticks a beat: a 1/16 is 24, a 1/16 triplet 16 */

enum { SQ_BASS, SQ_LEAD, SQ_PAD };
enum { GT_REST, GT_NOTE, GT_TIE };
#define SF_ACC 1u
#define SF_SLIDE 2u
#define SF_UP 4u
#define SF_DOWN 8u
enum { CH_NONE, CH_MIN, CH_MAJ, CH_MIN7, CH_MAJ7, CH_SUS2, CH_SUS4, CH_FIFTH, SQ_NCHORD };
enum { TM_16, TM_16T, TM_8, TM_32, SQ_NTIME };
enum { KM_TRANSPOSE, KM_PLAY };        /* the keys, while a voice's sequence runs: transpose it, or play over it */
enum { SC_MINOR, SC_PHRYGIAN, SC_DORIAN, SC_PENT, SC_MAJOR, SC_CHROMATIC, SQ_NSCALE };
extern const char *const SQ_CHORD_NAME[SQ_NCHORD];
extern const char *const SQ_TIME_NAME[SQ_NTIME];
extern const char *const SQ_SCALE_NAME[SQ_NSCALE];
extern const uint16_t SQ_SCALE_POOL[SQ_NSCALE];   /* bit i: the root + i semitones */

typedef struct {
    uint8_t note, gate, flags, chord;
} sq_step_t;

typedef struct {
    sq_step_t step[SQ_NSTEP];
    uint8_t len, time, rsv[2];
} sq_bank_t;

typedef struct {
    uint8_t bank[SQ_NCHAIN];           /* 0..9 */
    uint8_t reps[SQ_NCHAIN];           /* 1..8 */
    uint8_t count, rsv[3];             /* entries in use, 0..16 */
} sq_chain_t;

/* a set's sequences (saved with it) */
typedef struct {
    sq_bank_t bank[SQ_NVOICE][SQ_NBANK];
    sq_chain_t chain[SQ_NVOICE];
    uint8_t link[SQ_NVOICE];           /* 0 none, 1 group A, 2 group B */
    uint8_t map[SQ_NVOICE][SQ_NBANK];  /* when its group goes to bank b, this voice goes to map[v][b] */
    uint8_t keymode[SQ_NVOICE];        /* KM_* */
    uint8_t first[SQ_NVOICE];          /* the bank each voice starts on */
    uint8_t root, scale, swing, rsv;   /* root 0..11 (C..B), SC_*, swing 0..100 (50% to 75%) */
} sq_set_t;

/* what comes out: a note on (note, accent, slide: glide into it from the note held, chord: the pad's), or off */
enum { SQ_ON, SQ_OFF };
typedef void (*sq_out_fn)(void *ctx, int voice, int type, int note, int acc, int slide, int chord);

/* a voice as it plays (read by the screen) */
typedef struct {
    int bank;                          /* the bank playing */
    int queued, qnow, qalone;          /* a bank picked (-1 none); to land on the next step; leaving the link */
    int chain_on, chain_pos, chain_rep;
    int step;                          /* the step playing (-1 before its first) */
    int tick;                          /* ticks into the bank */
    int oct, oct_to;                   /* the octave shift, and the one to land on the next step */
    int transpose;                     /* semitones */
    int seq_on, seq_on_to;             /* the sequence plays; turned on, waiting for the bank's start */
    int mute;
    int held;                          /* a note of the sequence's sounding */
    int hold;                          /* the step playing holds its gate into the next */
    int off_tick;                      /* when its gate lets go (-1 not this step) */
    int note;                          /* the note sounding (or the last), for the screen */
} sq_voice_t;

typedef struct {
    sq_set_t *set;
    sq_out_fn out;
    void *ctx;
    int playing;
    uint32_t ticks;                    /* since start */
    sq_voice_t v[SQ_NVOICE];
} sq_t;

void sq_set_default(sq_set_t *s);      /* empty banks of 16 steps, no chains or links, A minor */
int sq_set_valid(const sq_set_t *s);   /* 1: every value in range */
void sq_init(sq_t *q, sq_set_t *set, sq_out_fn out, void *ctx);
void sq_start(sq_t *q);                /* from every voice's first step (the bank it's on) */
void sq_stop(sq_t *q);                 /* every note off */
void sq_tick(sq_t *q);                 /* one tick (1/SQ_PPQN of a beat) */
int sq_step_ticks(int time);           /* a step's ticks for a bank's time */

/* live */
void sq_pick(sq_t *q, int v, int bank, int now, int alone);   /* now: on the next step; alone: not the link */
void sq_chain(sq_t *q, int v, int on); /* its chain on (from its first entry) or off */
void sq_octave(sq_t *q, int v, int oct);   /* -2..2, landing on the next step */
void sq_transpose(sq_t *q, int v, int semis);
void sq_seq(sq_t *q, int v, int on);   /* off at once (its note let go); on from the bank's first step */
void sq_mute(sq_t *q, int v, int on);
/* a key for voice v: transposes its sequence (KM_TRANSPOSE, sequence on; relative to C4), else 0 and the
 * engine plays the key on the voice itself. 1: taken as a transpose. */
int sq_key(sq_t *q, int v, int note);

/* the note a step plays now, with the voice's octave shift and transpose (0..127) */
int sq_note(const sq_t *q, int v, const sq_step_t *s);
/* a chord's notes from a root: up to four; the count */
int sq_chord(int root, int chord, int *notes);

/* ROLL: a new line for voice v in the set's key, from a seed: an acid bassline (notes on most steps, the root
 * most of all, octave jumps, accents, slides, ties), a lead (sparser, higher), or a pad (two chords a bar,
 * held). Same seed, same line. */
void sq_roll(sq_bank_t *b, int voice, int root, int scale, uint32_t seed);

/* SPDX-License-Identifier: GPL-3.0-only */
/* ACD-1's sequencer (see acdseq.h). */
#include "acdseq.h"

const char *const SQ_CHORD_NAME[SQ_NCHORD] = { "---", "min", "maj", "m7", "M7", "sus2", "sus4", "5th" };
const char *const SQ_TIME_NAME[SQ_NTIME] = { "1/16", "1/16T", "1/8", "1/32" };
const char *const SQ_SCALE_NAME[SQ_NSCALE] = { "Minor", "Phrygian", "Dorian", "Pent", "Major", "Chromatic" };
const uint16_t SQ_SCALE_POOL[SQ_NSCALE] = { 0x5AD, 0x5AB, 0x6AD, 0x4A9, 0xAB5, 0xFFF };

static const uint8_t TICKS[SQ_NTIME] = { SQ_PPQN / 4, SQ_PPQN / 6, SQ_PPQN / 2, SQ_PPQN / 8 };

int sq_step_ticks(int time)
{
    return TICKS[(unsigned)time < SQ_NTIME ? time : 0];
}

void sq_set_default(sq_set_t *s)
{
    int v, b;
    __builtin_memset(s, 0, sizeof *s);
    for (v = 0; v < SQ_NVOICE; v++)
        for (b = 0; b < SQ_NBANK; b++) {
            s->bank[v][b].len = SQ_NSTEP;
            s->map[v][b] = (uint8_t)b;
        }
    s->root = 9;                       /* A */
    s->scale = SC_MINOR;
}

int sq_set_valid(const sq_set_t *s)
{
    int v, b, i;
    if (s->root > 11 || s->scale >= SQ_NSCALE || s->swing > 100)
        return 0;
    for (v = 0; v < SQ_NVOICE; v++) {
        const sq_chain_t *c = &s->chain[v];
        if (s->link[v] > 2 || s->keymode[v] > KM_PLAY || s->first[v] >= SQ_NBANK || c->count > SQ_NCHAIN)
            return 0;
        for (i = 0; i < c->count; i++)
            if (c->bank[i] >= SQ_NBANK || c->reps[i] < 1 || c->reps[i] > 8)
                return 0;
        for (b = 0; b < SQ_NBANK; b++) {
            const sq_bank_t *k = &s->bank[v][b];
            if (s->map[v][b] >= SQ_NBANK || k->len < 1 || k->len > SQ_NSTEP || k->time >= SQ_NTIME)
                return 0;
            for (i = 0; i < SQ_NSTEP; i++)
                if (k->step[i].note > 127 || k->step[i].gate > GT_TIE || k->step[i].chord >= SQ_NCHORD ||
                    k->step[i].flags > 15)
                    return 0;
        }
    }
    return 1;
}

static void emit(sq_t *q, int v, int type, int note, int acc, int slide, int chord)
{
    if (q->out)
        q->out(q->ctx, v, type, note, acc, slide, chord);
}

static void release(sq_t *q, int v)
{
    sq_voice_t *s = &q->v[v];
    if (s->held) {
        emit(q, v, SQ_OFF, s->note, 0, 0, 0);
        s->held = 0;
    }
    s->hold = 0;
    s->off_tick = -1;
}

static void restart(sq_voice_t *s)
{
    s->tick = 0;
    s->step = -1;
}

void sq_init(sq_t *q, sq_set_t *set, sq_out_fn out, void *ctx)
{
    int v;
    __builtin_memset(q, 0, sizeof *q);
    q->set = set;
    q->out = out;
    q->ctx = ctx;
    for (v = 0; v < SQ_NVOICE; v++) {
        sq_voice_t *s = &q->v[v];
        s->bank = set->first[v] < SQ_NBANK ? set->first[v] : 0;
        s->queued = -1;
        s->seq_on = s->seq_on_to = 1;
        s->off_tick = -1;
        s->note = 48;
        restart(s);
    }
}

void sq_start(sq_t *q)
{
    int v;
    for (v = 0; v < SQ_NVOICE; v++) {
        sq_voice_t *s = &q->v[v];
        release(q, v);
        restart(s);
        s->chain_pos = s->chain_rep = 0;
        if (s->chain_on && q->set->chain[v].count)
            s->bank = q->set->chain[v].bank[0];
    }
    q->ticks = 0;
    q->playing = 1;
}

void sq_stop(sq_t *q)
{
    int v;
    for (v = 0; v < SQ_NVOICE; v++) {
        release(q, v);
        restart(&q->v[v]);
    }
    q->playing = 0;
}

static const sq_bank_t *bank_of(const sq_t *q, int v)
{
    return &q->set->bank[v][q->v[v].bank];
}

/* the first voice of v's group whose chain is on (the group's driver), or -1 */
static int driver(const sq_t *q, int v)
{
    int g = q->set->link[v], u;
    if (!g)
        return q->v[v].chain_on && q->set->chain[v].count ? v : -1;
    for (u = 0; u < SQ_NVOICE; u++)
        if (q->set->link[u] == g && q->v[u].chain_on && q->set->chain[u].count)
            return u;
    return -1;
}

/* voice v to bank b; with its link, the group's others to their map's bank for b, from their first step */
static void switch_to(sq_t *q, int v, int b, int alone)
{
    int g = q->set->link[v], u;
    q->v[v].bank = b;
    if (alone || !g)
        return;
    for (u = 0; u < SQ_NVOICE; u++)
        if (u != v && q->set->link[u] == g) {
            q->v[u].bank = q->set->map[u][b];
            q->v[u].queued = -1;
            restart(&q->v[u]);
        }
}

static int swing_off(const sq_t *q, int time, int st)
{
    if (time == TM_16T)
        return 0;
    return st * q->set->swing / 200;   /* at 100, the off-beat at 75% of the pair */
}

static int start_tick(const sq_t *q, int i, int time, int st)
{
    return i * st + ((i & 1) ? swing_off(q, time, st) : 0);
}

int sq_note(const sq_t *q, int v, const sq_step_t *s)
{
    const sq_voice_t *p = &q->v[v];
    int n = s->note + 12 * p->oct + p->transpose;
    if (s->flags & SF_UP)
        n += 12;
    if (s->flags & SF_DOWN)
        n -= 12;
    return n < 0 ? 0 : n > 127 ? 127 : n;
}

/* the bank playing came to its end: a pick waiting, or the chain's next */
static void bank_end(sq_t *q, int v)
{
    sq_voice_t *s = &q->v[v];
    int target = -1, alone = 0, d;
    if (s->queued >= 0) {
        target = s->queued;
        alone = s->qalone;
        s->queued = -1;
    } else if ((d = driver(q, v)) == v) {
        const sq_chain_t *c = &q->set->chain[v];
        int n = c->count;              /* (the screen can shorten the chain as it plays) */
        if (s->chain_pos >= n)
            s->chain_pos = n - 1, s->chain_rep = 8;
        if (++s->chain_rep >= c->reps[s->chain_pos]) {
            s->chain_rep = 0;
            s->chain_pos = (s->chain_pos + 1) % n;
        }
        target = c->bank[s->chain_pos];
    }
    restart(s);
    if (target >= 0 && (target != s->bank || q->set->link[v]))
        switch_to(q, v, target, alone);
}

/* step i of voice v begins */
static void step_begin(sq_t *q, int v, int i)
{
    sq_voice_t *s = &q->v[v];
    const sq_bank_t *b = bank_of(q, v);
    const sq_step_t *st = &b->step[i];
    const sq_step_t *nx = &b->step[(i + 1) % b->len];
    int ticks = sq_step_ticks(b->time);
    int start = s->tick;
    s->step = i;
    s->oct = s->oct_to;
    if (i == 0 && s->seq_on_to && !s->seq_on)
        s->seq_on = 1;
    if (!s->seq_on)
        return;
    if (st->gate == GT_NOTE) {
        int slide = s->held && s->hold;
        int n = sq_note(q, v, st);
        if (s->mute) {
            release(q, v);
            return;
        }
        if (s->held && !slide)
            release(q, v);
        emit(q, v, SQ_ON, n, (st->flags & SF_ACC) != 0, slide, v == SQ_PAD ? st->chord : 0);
        s->note = n;
        s->held = 1;
    } else if (st->gate == GT_REST || !s->held) {
        release(q, v);
        return;
    }
    /* a note or a tie: held into the next step, or let go half way */
    s->hold = (st->flags & SF_SLIDE) || nx->gate == GT_TIE;
    s->off_tick = s->hold ? -1 : start + (ticks / 2 > 0 ? ticks / 2 : 1);
}

void sq_tick(sq_t *q)
{
    int v;
    if (!q->playing)
        return;
    /* first the banks that end (and the picks that land now): they can move other voices to their first step */
    for (v = 0; v < SQ_NVOICE; v++) {
        sq_voice_t *s = &q->v[v];
        const sq_bank_t *b = bank_of(q, v);
        int st = sq_step_ticks(b->time);
        if (s->tick >= b->len * st)
            bank_end(q, v);
        if (s->queued >= 0 && s->qnow) {
            int i = s->step + 1;
            b = bank_of(q, v);
            st = sq_step_ticks(b->time);
            if (i >= b->len || s->tick == start_tick(q, i, b->time, st)) {
                int nb = s->queued, keep = s->step;
                s->queued = -1;
                switch_to(q, v, nb, s->qalone);
                b = bank_of(q, v);
                st = sq_step_ticks(b->time);
                /* keep the place, in the new bank's steps */
                if (keep + 1 >= b->len) {
                    restart(s);
                } else {
                    s->step = keep;
                    s->tick = start_tick(q, keep + 1, b->time, st);
                }
            }
        }
    }
    /* then each voice's step and gate */
    for (v = 0; v < SQ_NVOICE; v++) {
        sq_voice_t *s = &q->v[v];
        const sq_bank_t *b = bank_of(q, v);
        int st = sq_step_ticks(b->time);
        int i = s->step + 1;
        if (i < b->len && s->tick == start_tick(q, i, b->time, st))
            step_begin(q, v, i);
        if (s->off_tick >= 0 && s->tick >= s->off_tick) {
            s->off_tick = -1;
            if (s->held && !s->hold) {
                emit(q, v, SQ_OFF, s->note, 0, 0, 0);
                s->held = 0;
            }
        }
        s->tick++;
    }
    q->ticks++;
}

void sq_pick(sq_t *q, int v, int bank, int now, int alone)
{
    sq_voice_t *s;
    if ((unsigned)v >= SQ_NVOICE || (unsigned)bank >= SQ_NBANK)
        return;
    s = &q->v[v];
    s->chain_on = 0;
    if (!alone && q->set->link[v]) {   /* a hand on the group: its chains wait too */
        int u;
        for (u = 0; u < SQ_NVOICE; u++)
            if (q->set->link[u] == q->set->link[v])
                q->v[u].chain_on = 0;
    }
    if (!q->playing) {
        switch_to(q, v, bank, alone);
        s->queued = -1;
        return;
    }
    s->queued = bank;
    s->qnow = now ? 1 : 0;
    s->qalone = alone ? 1 : 0;
}

void sq_chain(sq_t *q, int v, int on)
{
    sq_voice_t *s;
    if ((unsigned)v >= SQ_NVOICE)
        return;
    s = &q->v[v];
    s->chain_on = on && q->set->chain[v].count > 0;
    s->chain_pos = 0;
    s->chain_rep = 0;
    if (s->chain_on) {
        /* from the first entry: now when stopped, else at the end of the bank playing */
        int b = q->set->chain[v].bank[0];
        if (!q->playing) {
            switch_to(q, v, b, 0);
        } else {
            s->queued = b;
            s->qnow = 0;
            s->qalone = 0;
            s->chain_rep = 0;          /* its first pass starts when the queue lands */
        }
    }
}

void sq_octave(sq_t *q, int v, int oct)
{
    if ((unsigned)v >= SQ_NVOICE)
        return;
    if (oct < -2)
        oct = -2;
    if (oct > 2)
        oct = 2;
    q->v[v].oct_to = oct;
    if (!q->playing)
        q->v[v].oct = oct;
}

void sq_transpose(sq_t *q, int v, int semis)
{
    if ((unsigned)v >= SQ_NVOICE)
        return;
    if (semis < -24)
        semis = -24;
    if (semis > 24)
        semis = 24;
    q->v[v].transpose = semis;
}

void sq_seq(sq_t *q, int v, int on)
{
    sq_voice_t *s;
    if ((unsigned)v >= SQ_NVOICE)
        return;
    s = &q->v[v];
    if (!on) {
        release(q, v);
        s->seq_on = s->seq_on_to = 0;
    } else {
        s->seq_on_to = 1;
        if (!q->playing)
            s->seq_on = 1;
    }
}

void sq_mute(sq_t *q, int v, int on)
{
    if ((unsigned)v >= SQ_NVOICE)
        return;
    q->v[v].mute = on ? 1 : 0;
    if (on)
        release(q, v);
}

int sq_key(sq_t *q, int v, int note)
{
    if ((unsigned)v >= SQ_NVOICE)
        return 0;
    if (q->set->keymode[v] == KM_TRANSPOSE && q->v[v].seq_on && q->playing) {
        sq_transpose(q, v, note - 60);
        return 1;
    }
    return 0;
}

int sq_chord(int root, int chord, int *notes)
{
    static const int8_t IV[SQ_NCHORD][4] = {
        { 0, -1, -1, -1 }, { 0, 3, 7, -1 }, { 0, 4, 7, -1 }, { 0, 3, 7, 10 },
        { 0, 4, 7, 11 }, { 0, 2, 7, -1 }, { 0, 5, 7, -1 }, { 0, 7, 12, -1 },
    };
    int i, n = 0;
    if ((unsigned)chord >= SQ_NCHORD)
        chord = CH_NONE;
    for (i = 0; i < 4 && IV[chord][i] >= 0; i++) {
        int x = root + IV[chord][i];
        if (x >= 0 && x <= 127)
            notes[n++] = x;
    }
    return n;
}

/* ---- ROLL ---- */
static uint32_t rnd(uint32_t *s)
{
    uint32_t x = *s;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return *s = x;
}

static int chance(uint32_t *s, int pct)
{
    return (int)(rnd(s) % 100u) < pct;
}

/* a degree (0-based) of the scale's notes, as semitones from the root (degrees past the scale go up octaves) */
static int degree(int scale, int d)
{
    int steps[12], n = 0, i, oct;
    uint16_t pool = SQ_SCALE_POOL[(unsigned)scale < SQ_NSCALE ? scale : 0];
    for (i = 0; i < 12; i++)
        if (pool & (1u << i))
            steps[n++] = i;
    oct = 0;
    while (d < 0) {
        d += n;
        oct--;
    }
    while (d >= n) {
        d -= n;
        oct++;
    }
    return steps[d] + 12 * oct;
}

static int scale_len(int scale)
{
    int i, n = 0;
    for (i = 0; i < 12; i++)
        if (SQ_SCALE_POOL[scale] & (1u << i))
            n++;
    return n;
}

void sq_roll(sq_bank_t *b, int voice, int root, int scale, uint32_t seed)
{
    uint32_t s = seed * 2654435761u + 0x9E3779B9u;
    int i, n;
    if ((unsigned)scale >= SQ_NSCALE)
        scale = SC_MINOR;
    root = ((root % 12) + 12) % 12;
    n = scale_len(scale);
    __builtin_memset(b, 0, sizeof *b);
    b->len = SQ_NSTEP;
    b->time = TM_16;
    if (!s)
        s = 1;
    if (voice == SQ_PAD) {
        /* two chords a bar: a root on steps 0 and 8, the rest tied */
        static const int8_t PROG[6][2] = { { 0, 5 }, { 0, 3 }, { 0, 6 }, { 0, 4 }, { 5, 6 }, { 0, 2 } };
        int p = (int)(rnd(&s) % 6u), half;
        for (half = 0; half < 2; half++) {
            int d = PROG[p][half] % n;
            int third = degree(scale, d + 2) - degree(scale, d);
            int fifth = degree(scale, d + 4) - degree(scale, d);
            sq_step_t *st = &b->step[half * 8];
            st->note = (uint8_t)(48 + root + degree(scale, d));
            st->gate = GT_NOTE;
            if (fifth != 7)
                st->chord = CH_SUS4;
            else if (third == 3)
                st->chord = chance(&s, 30) ? CH_MIN7 : CH_MIN;
            else
                st->chord = chance(&s, 30) ? CH_MAJ7 : CH_MAJ;
            for (i = 1; i < 8; i++)
                b->step[half * 8 + i].gate = GT_TIE;
        }
        return;
    }
    {
        int base = voice == SQ_BASS ? 24 + root : 48 + root;   /* A: A1 for the bass, A3 for the lead */
        int pnote = voice == SQ_BASS ? 74 : 55, ptie = voice == SQ_BASS ? 10 : 18;
        int pacc = voice == SQ_BASS ? 28 : 15, pslide = voice == SQ_BASS ? 20 : 12;
        int pup = voice == SQ_BASS ? 18 : 10;
        int prev = GT_REST, d = 0;
        for (i = 0; i < SQ_NSTEP; i++) {
            sq_step_t *st = &b->step[i];
            int r = (int)(rnd(&s) % 100u);
            if (i == 0 || r < pnote) {
                /* the root most of all, else a step or a leap from the last, in the scale */
                int w = (int)(rnd(&s) % 100u);
                if (i == 0 || w < 35)
                    d = 0;
                else if (w < 55)
                    d = 4 % n;                     /* the fifth (or near it) */
                else if (w < 80)
                    d += (rnd(&s) & 1) ? 1 : -1;
                else
                    d = (int)(rnd(&s) % (unsigned)n);
                if (d < -2)
                    d = -2;
                if (d > n)
                    d = n;
                st->gate = GT_NOTE;
                st->note = (uint8_t)(base + degree(scale, d));
                if (chance(&s, pacc))
                    st->flags |= SF_ACC;
                if (chance(&s, pslide))
                    st->flags |= SF_SLIDE;
                if (chance(&s, pup))
                    st->flags |= SF_UP;
            } else if (prev != GT_REST && r < pnote + ptie) {
                st->gate = GT_TIE;
            } else {
                st->gate = GT_REST;
            }
            prev = st->gate;
        }
    }
}

/* SPDX-License-Identifier: GPL-3.0-only */
/* RTM-8's sequencer (rtseq.h). RedtailWorks. */
#include "rtseq.h"

const char *const RS_TIME_NAME[RS_NTIME] = { "1/16", "1/16T", "1/8", "1/32" };
const char *const RS_PROB_NAME[4] = { "100%", "75%", "50%", "25%" };

int rs_step_ticks(int time)
{
    static const int T[RS_NTIME] = { 24, 16, 48, 12 };
    return T[(unsigned)time < RS_NTIME ? time : 0];
}

/* ------------------------------------------------------------- the data --- */
static int two(const uint32_t m[2][RS_NDRUM], int d, int s)
{
    return (int)((m[0][d] >> s & 1u) | (m[1][d] >> s & 1u) << 1);
}
static void two_set(uint32_t m[2][RS_NDRUM], int d, int s, int v)
{
    uint32_t b = 1u << s;
    m[0][d] = (v & 1) ? m[0][d] | b : m[0][d] & ~b;
    m[1][d] = (v & 2) ? m[1][d] | b : m[1][d] & ~b;
}
int rs_sub(const rs_pat_t *p, int d, int s) { return two(p->sub, d, s) + 1; }
void rs_set_sub(rs_pat_t *p, int d, int s, int n) { two_set(p->sub, d, s, (n < 1 ? 1 : n > 4 ? 4 : n) - 1); }
int rs_prob(const rs_pat_t *p, int d, int s) { return two(p->prob, d, s); }
void rs_set_prob(rs_pat_t *p, int d, int s, int v) { two_set(p->prob, d, s, v < 0 ? 0 : v > 3 ? 3 : v); }

static uint32_t rot(uint32_t m, int len, int n)
{
    uint32_t keep = len >= 32 ? 0u : m & ~((1u << len) - 1u), out = 0;
    int s;
    n %= len;
    if (n < 0)
        n += len;
    for (s = 0; s < len; s++)
        if (m >> s & 1u)
            out |= 1u << ((s + n) % len);
    return out | keep;
}

void rs_shift(rs_pat_t *p, int t, int n)
{
    int len = p->len ? p->len : 16, s;
    if (t >= 0 && t < RS_NDRUM) {
        p->on[t] = rot(p->on[t], len, n);
        p->sub[0][t] = rot(p->sub[0][t], len, n);
        p->sub[1][t] = rot(p->sub[1][t], len, n);
        p->prob[0][t] = rot(p->prob[0][t], len, n);
        p->prob[1][t] = rot(p->prob[1][t], len, n);
    } else if (t == RS_ACC) {
        p->acc = rot(p->acc, len, n);
    } else if (t == RS_BASS) {
        uint8_t no[RS_NSTEP], fl[RS_NSTEP];
        n %= len;
        if (n < 0)
            n += len;
        for (s = 0; s < len; s++) {
            no[(s + n) % len] = p->note[s];
            fl[(s + n) % len] = p->bflag[s];
        }
        for (s = 0; s < len; s++) {
            p->note[s] = no[s];
            p->bflag[s] = fl[s];
        }
    }
}

void rs_clear(rs_pat_t *p, int t)
{
    int d, s;
    for (d = 0; d < RS_NDRUM; d++)
        if (t < 0 || t == d) {
            p->on[d] = 0;
            p->sub[0][d] = p->sub[1][d] = p->prob[0][d] = p->prob[1][d] = 0;
        }
    if (t < 0 || t == RS_ACC)
        p->acc = 0;
    if (t < 0 || t == RS_BASS)
        for (s = 0; s < RS_NSTEP; s++) {
            p->bflag[s] = GT_REST;
            p->note[s] = 36;
        }
}

void rs_set_default(rs_set_t *s)
{
    int i, j;
    uint8_t *b = (uint8_t *)s;
    for (j = 0; j < (int)sizeof *s; j++)
        b[j] = 0;
    for (i = 0; i < RS_NPAT; i++) {
        rs_clear(&s->pat[i], -1);
        s->pat[i].len = 16;
        s->pat[i].time = TM_16;
    }
}

int rs_set_valid(const rs_set_t *s)
{
    int i, j;
    if (s->chain_n > RS_NCHAIN || s->first >= RS_NPAT)
        return 0;
    for (i = 0; i < RS_NCHAIN; i++)
        if (s->chain[i] >= RS_NPAT)
            return 0;
    for (i = 0; i < RS_NPAT; i++) {
        const rs_pat_t *p = &s->pat[i];
        if (p->len < 1 || p->len > RS_NSTEP || p->time >= RS_NTIME || p->shuffle > 100)
            return 0;
        for (j = 0; j < RS_NSTEP; j++)
            if (p->note[j] > 127 || (p->bflag[j] & BF_GATE) > GT_TIE || p->bflag[j] > 15)
                return 0;
    }
    return 1;
}

/* ------------------------------------------------------------- playing --- */
static uint32_t rnd(rs_t *q)
{
    uint32_t x = q->rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return q->rng = x;
}

static void bass_off(rs_t *q)
{
    if (q->held)
        q->out(q->ctx, RS_OFF, RS_BASS, q->bass_note, 0, 0);
    q->held = 0;
    q->hold = 0;
    q->off_at = 0;
}

void rs_init(rs_t *q, rs_set_t *set, rs_out_fn out, void *ctx)
{
    uint8_t *b = (uint8_t *)q;
    unsigned i;
    for (i = 0; i < sizeof *q; i++)
        b[i] = 0;
    q->set = set;
    q->out = out;
    q->ctx = ctx;
    q->queued = -1;
    q->loop_to = -1;
    q->step = -1;
    q->pat = set->first < RS_NPAT ? set->first : 0;
    q->rng = 0x9E3779B9u;
}

void rs_start(rs_t *q)
{
    int i;
    q->playing = 1;
    q->ticks = 0;
    q->next_at = 0;
    q->step = -1;
    q->loop_on = 0;
    if (q->queued >= 0)
        q->pat = q->queued;
    else if (q->chain_on && q->set->chain_n)
        q->pat = q->set->chain[q->chain_pos = 0];
    q->queued = -1;
    for (i = 0; i < RS_NDRUM; i++)
        q->r_left[i] = 0;
}

void rs_stop(rs_t *q)
{
    int i;
    bass_off(q);
    q->playing = 0;
    q->step = -1;
    q->loop_on = 0;
    q->loop_to = -1;
    for (i = 0; i < RS_NDRUM; i++)
        q->r_left[i] = 0;
}

void rs_pick(rs_t *q, int pat, int now)
{
    if ((unsigned)pat >= RS_NPAT)
        return;
    q->chain_on = 0;
    if (!q->playing) {
        q->pat = pat;
        q->queued = -1;
        return;
    }
    q->queued = pat;
    q->qnow = now;
}

void rs_chain(rs_t *q, int on)
{
    q->chain_on = on && q->set->chain_n;
    q->chain_pos = 0;
    if (!q->chain_on)
        return;
    if (!q->playing)
        q->pat = q->set->chain[0];
    else {
        q->queued = q->set->chain[0];
        q->qnow = 0;
    }
}

void rs_mute(rs_t *q, int t, int on)
{
    if ((unsigned)t >= RS_NTRACK)
        return;
    q->mute[t] = (uint8_t)(on != 0);
    if (t == RS_BASS && on)
        bass_off(q);
}

void rs_fill(rs_t *q, int on) { q->fill = on != 0; }

void rs_loop(rs_t *q, int from, int len)
{
    if (len <= 0) {
        q->loop_to = q->loop_on ? -2 : -1;
        return;
    }
    q->loop_to = from < 0 ? 0 : from;
    q->loop_to_len = len;
}

static int prob_ok(rs_t *q, int pr)
{
    uint32_t r = rnd(q) >> 8;
    return pr == 0 ? 1 : pr == 1 ? (r & 3u) != 0 : pr == 2 ? (r & 1u) != 0 : (r & 3u) == 0;
}

static void play_step(rs_t *q, const rs_pat_t *p, int s, int st)
{
    int acc = (int)(p->acc >> s & 1u) && !q->mute[RS_ACC], d, len = p->len;
    int fl = p->bflag[s], gate = fl & (int)BF_GATE, next = (s + 1) % len;
    for (d = 0; d < RS_NDRUM; d++) {
        int on = (int)(p->on[d] >> s & 1u), n = rs_sub(p, d, s), pr = rs_prob(p, d, s), vel = acc ? 127 : 92;
        if (q->fill) {                 /* the fill: snare and hats rolling, louder toward the bar's end */
            int late = s >= len - 4;
            if (d == 1)
                on = on || (s & 1) || late, n = late ? 2 + (s - (len - 4)) / 2 : n;
            else if (d == 2)
                on = 1, n = n < 2 ? 2 : n;
            vel = 70 + 57 * s / (len > 1 ? len - 1 : 1);
            pr = 0;
        }
        if (!on || q->mute[d] || !prob_ok(q, pr))
            continue;
        q->out(q->ctx, RS_HIT, d, 0, vel, 0);
        q->r_left[d] = n - 1;
        if (n > 1) {
            q->r_gap[d] = st / n;
            q->r_at[d] = q->ticks + (uint32_t)q->r_gap[d];
            q->r_vel[d] = vel * 4 / 5;
        }
    }
    if (q->mute[RS_BASS])
        return;
    if (gate == GT_NOTE) {
        int slide = q->held && q->hold;
        int note = p->note[s];
        if (q->held && !slide)
            bass_off(q);
        q->out(q->ctx, RS_ON, RS_BASS, note, (fl & BF_ACC) ? 127 : 92, slide);
        q->held = 1;
        q->bass_note = note;
    } else if (gate == GT_REST) {
        bass_off(q);
    }                                  /* a tie: the note held carries on */
    if (q->held) {
        q->hold = (fl & BF_SLIDE) != 0 || (p->bflag[next] & BF_GATE) == GT_TIE;
        q->off_at = q->hold ? 0 : q->ticks + (uint32_t)(st / 2);
    }
}

static void next_step(rs_t *q)
{
    const rs_pat_t *p = &q->set->pat[q->pat];
    int s, st, sw;
    if (q->loop_to == -2) {
        q->loop_on = 0;
        q->loop_to = -1;
    }
    if (q->loop_to >= 0) {
        q->loop_on = 1;
        q->loop_from = q->loop_to < p->len ? q->loop_to : 0;
        q->loop_len = q->loop_to_len;
        q->loop_to = -1;
        s = q->loop_from;
    } else if (q->loop_on) {
        s = q->step + 1;
        if (s >= q->loop_from + q->loop_len || s >= p->len)
            s = q->loop_from;
    } else {
        s = q->step + 1;
        if (q->queued >= 0 && q->qnow) {
            q->pat = q->queued;
            q->queued = -1;
            p = &q->set->pat[q->pat];
            if (s >= p->len)
                s = 0;
        } else if (s >= p->len) {
            s = 0;
            if (q->queued >= 0) {
                q->pat = q->queued;
                q->queued = -1;
            } else if (q->chain_on && q->set->chain_n) {
                q->chain_pos = (q->chain_pos + 1) % q->set->chain_n;
                q->pat = q->set->chain[q->chain_pos];
            }
            p = &q->set->pat[q->pat];
        }
    }
    q->step = s;
    st = rs_step_ticks(p->time);
    sw = st * p->shuffle / 200;
    play_step(q, p, s, st);
    q->next_at = q->ticks + (uint32_t)((s & 1) ? st - sw : st + sw);
}

void rs_tick(rs_t *q)
{
    int d;
    if (!q->playing)
        return;
    for (d = 0; d < RS_NDRUM; d++)
        if (q->r_left[d] > 0 && q->ticks >= q->r_at[d]) {
            q->out(q->ctx, RS_HIT, d, 0, q->r_vel[d], 0);
            q->r_left[d]--;
            q->r_at[d] += (uint32_t)q->r_gap[d];
        }
    if (q->off_at && q->ticks >= q->off_at)
        bass_off(q);
    if (q->ticks >= q->next_at)
        next_step(q);
    q->ticks++;
}

/* ------------------------------------------------------------- roll --- */
void rs_roll_bass(rs_pat_t *p, int root, uint32_t seed)
{
    static const int8_t MINOR[7] = { 0, 3, 5, 7, 10, 12, 0 };
    rs_t r;
    int s;
    r.rng = seed * 2654435761u + 1u;
    for (s = 0; s < RS_NSTEP; s++) {
        uint32_t x = rnd(&r) >> 4;
        int g = x % 100u < 70u ? GT_NOTE : x % 100u < 80u && s ? GT_TIE : GT_REST, fl = g;
        int deg = (int)(rnd(&r) >> 5) % 7, note = 36 + root % 12 + MINOR[deg];
        if (s % 4 == 0 && g == GT_REST)
            fl = g = GT_NOTE;
        if ((rnd(&r) >> 6) % 100u < 15u)
            note += 12;
        if (g == GT_NOTE && (rnd(&r) >> 7) % 100u < 28u)
            fl |= (int)BF_ACC;
        if (g != GT_REST && (rnd(&r) >> 3) % 100u < 16u)
            fl |= (int)BF_SLIDE;
        p->note[s] = (uint8_t)note;
        p->bflag[s] = (uint8_t)fl;
    }
}

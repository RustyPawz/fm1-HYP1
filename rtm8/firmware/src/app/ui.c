/* SPDX-License-Identifier: GPL-3.0-only */
/* RTM-8 UI: the panel and the screen of a drum and bass box. Part of the unity build (after gfx.c and project.c);
 * the host simulator includes it too. The panel's handling (knobs, help cards, the boot cards, remote) is
 * ACD-1's, by way of BIT-1.
 *
 *   WHITE KEYS     the sixteen steps: each one on / off for the track picked (the bass: a note / a rest)
 *   BLACK KEYS 1-8 the track: kick, snare, closed hat, open hat, clap, perc, bass, accent
 *   BLACK KEY 9    steps 1-16 / 17-32 (a pattern longer than 16)    BLACK 10 (held): FILL    BLACK 11: TAP TEMPO
 *   KNOB 1-4       the track's four (SEL held: its other four). The accent track's: the master's
 *   SEL + WHITE    pattern 1-16, queued to the end of the pattern playing      (SEL + PRESETS: on the next step)
 *   PRESETS        the pattern (queued; SEL: now)        ALGORITHM   the track        SELECT   the page's (Pattern:
 *                  the tempo; Step: the step; Sound, FX, Setup: the page; Song: the entry)
 *   EDIT held      + two white keys: a step loop between them, while it's held. EDIT: copy the pattern to the next
 *                  empty one (SEL: clear the track). Song: add the pattern playing (SEL: the last one off)
 *   FX             the chain on / off; held: black keys mute tracks, white keys 1-8 solo them
 *   OCT- / OCT+    the track a step earlier / later (pattern shift); SEL: the keys' octave (the bass)
 *   PLAY           play / stop (SEL: from the top)
 *   REC            playing: a white key records the track on the step playing (the bass: every key a note,
 *                  written at the step playing, or at the cursor when stopped). SEL + REC: roll a bass line
 *   HOME PATTERN   SEQ STEP   ENV SOUND (again: the next bank)   LFO FX (again: the next)   ARP SONG
 *   GLO SETUP (again: the device)   SEL + GLO: REMOTE, the panel plays the browser's emulator
 *   SAVE           saves the set (and the device); held 1.5 s on SETUP: the set as it came */
#include "../dsp/fastmath.h"

enum { V_PAT, V_STEP, V_SOUND, V_FX, V_SONG, V_SETUP, NVIEWS };
static const char *const VIEW_NAME[NVIEWS] = {"Pattern", "Step", "Sound", "FX", "Song", "Setup"};
static const uint8_t VIEW_BTN[NVIEWS] = {B_HOME, B_SEQ, B_ENV, B_LFO, B_ARP, B_GLO};
enum { K_SUB = 200, K_PROB, K_SACC, K_LEN, K_TIME, K_SHUF, K_PAT, K_NOTE, K_GATE, K_FLAG, K_CPAT, K_CHON, K_SET, K_NONE };
static const char *const K_LABEL[K_NONE - K_SUB] = {"Sub-steps", "Chance", "Accent", "Length", "Time", "Shuffle",
                                                    "Pattern", "Note", "Gate", "Acc/Slide", "Pattern", "Chain", "Set"};
#define SETUP_PAGES 2
#define NTRK RS_NTRACK

static struct {
    uint8_t view, track, rec, fxwin, page;
    uint8_t shift;                     /* SEL held: the second set of knobs */
    uint8_t bpage[NTRK], fxpage, setpage;
    uint8_t step;                      /* Step: the step at the cursor (0..31) */
    uint8_t ent;                       /* Song: the entry at the cursor */
    uint8_t mutes;
    int8_t loop_a;                     /* EDIT held: the step loop's first key (-1 none) */
    uint8_t loop_used, fill;
    uint32_t btn, keys, btn_used;
    uint32_t enc_t[NE];
    uint8_t enc_run[NE];
    uint32_t down_t[NB];
    uint32_t turn_t;
    uint8_t help;
    uint8_t reset_done;
    uint8_t dirty;                      /* unsaved: 1 the set, 2 the device's settings */
    uint32_t act_t;
    char msg[2][24];
    uint32_t msg_until;
    int8_t touched;
    uint32_t touch_until;
    uint32_t frame;
    uint32_t sig[3];
    uint32_t saves;                    /* (the Setup page's list redraws after a save) */
    uint32_t boot_t;
    uint8_t splash, splash_step;
    uint8_t key_note[NKEYS];           /* each held key: the bass note it plays + 1 (0: none) */
    uint8_t midi_held[128];            /* MIDI in notes held for the bass */
    uint32_t discard_until;            /* a set changed with changes unsaved: a second turn before this drops them */
    uint32_t seed;
    uint32_t tap_t[4];                 /* tap tempo: the last taps */
    uint8_t taps;
} ui;
uint32_t ui_splash_ms = 3200u;          /* the boot cards: RedtailWorks, then RTM-8 (the host's tests set 0) */

/* ------------------------------------------------------------- themes --- */
/* Yellow (black on acid yellow), Green (phosphor on black), Purple, Blue, Red. Each has its own three voice
 * colours, and a swatch (its colour, for the Setup page). */
typedef struct {
    uint16_t bg, panel, line, dim, text, acc, hot, cold, sw;
    uint16_t vc[3];
} theme_t;
static const theme_t THEMES[AC_NTHEMES] = {
    {RGB(250, 222, 30), RGB(232, 198, 18), RGB(178, 146, 10), RGB(96, 76, 10), RGB(18, 14, 6), RGB(18, 14, 6),
     RGB(214, 36, 24), RGB(60, 46, 8), RGB(250, 222, 30), {RGB(24, 18, 8), RGB(200, 36, 24), RGB(24, 84, 190)}},
    {RGB(4, 12, 6), RGB(12, 34, 16), RGB(26, 72, 34), RGB(70, 160, 80), RGB(176, 255, 176), RGB(80, 255, 110),
     RGB(226, 255, 120), RGB(40, 200, 90), RGB(80, 255, 110), {RGB(80, 255, 110), RGB(210, 255, 90), RGB(60, 224, 200)}},
    {RGB(16, 6, 26), RGB(42, 18, 64), RGB(80, 42, 114), RGB(164, 124, 204), RGB(242, 230, 255), RGB(200, 110, 255),
     RGB(255, 220, 80), RGB(130, 92, 222), RGB(200, 110, 255), {RGB(200, 110, 255), RGB(255, 120, 200), RGB(110, 200, 255)}},
    {RGB(4, 10, 28), RGB(14, 30, 66), RGB(32, 62, 112), RGB(124, 152, 204), RGB(232, 240, 255), RGB(60, 170, 255),
     RGB(255, 210, 60), RGB(80, 140, 230), RGB(60, 170, 255), {RGB(60, 170, 255), RGB(120, 240, 220), RGB(190, 150, 255)}},
    {RGB(20, 4, 4), RGB(54, 14, 12), RGB(98, 32, 26), RGB(196, 124, 114), RGB(255, 236, 230), RGB(255, 60, 40),
     RGB(255, 200, 60), RGB(230, 90, 70), RGB(255, 60, 40), {RGB(255, 60, 40), RGB(255, 162, 60), RGB(255, 110, 164)}},
};
static int theme_i(void) { int t = par_get(P_THEME); return (unsigned)t < AC_NTHEMES ? t : 0; }
static const theme_t *th(void) { return &THEMES[theme_i()]; }
#define K_BG (th()->bg)
#define K_PANEL (th()->panel)
#define K_LINE (th()->line)
#define K_DIM (th()->dim)
#define K_TEXT (th()->text)
#define K_ACC (th()->acc)
#define K_HOT (th()->hot)
#define K_COLD (th()->cold)
/* each track's colour: the theme's hot, accent and cold, its three voice colours, the text */
static uint16_t TC(int t)
{
    const theme_t *m = th();
    switch (t) {
    case 0: return m->hot;
    case 1: return m->vc[1];
    case 2: return m->cold;
    case 3: return m->vc[2];
    case 4: return m->acc;
    case 5: return m->dim;
    case 6: return m->vc[0];
    default: return m->text;
    }
}

static void say(const char *a, const char *b)
{
    uint32_t i;
    for (i = 0; i < 23u && a && a[i]; i++)
        ui.msg[0][i] = a[i];
    ui.msg[0][i] = 0;
    for (i = 0; i < 23u && b && b[i]; i++)
        ui.msg[1][i] = b[i];
    ui.msg[1][i] = 0;
    ui.msg_until = plat_ms() + 1500u;
}
void ui_say(const char *a, const char *b) { say(a, b); }

static char *itoa_u(uint32_t v, char *b)
{
    char t[12];
    int n = 0;
    do {
        t[n++] = (char)('0' + v % 10u);
        v /= 10u;
    } while (v);
    while (n)
        *b++ = t[--n];
    *b = 0;
    return b;
}
static char *scpy(char *d, const char *s)
{
    while (*s)
        *d++ = *s++;
    *d = 0;
    return d;
}
static void caps(char *d, const char *s, int n)
{
    int i;
    for (i = 0; i < n - 1 && s[i]; i++)
        d[i] = (char)(s[i] >= 'a' && s[i] <= 'z' ? s[i] - 32 : s[i]);
    d[i] = 0;
}
static void note_name(int n, char *b)            /* "A2", "C#4" (C4 = 60) */
{
    int o = n / 12 - 1;
    b = scpy(b, AC_NOTE_NAME[n % 12]);
    if (o < 0)
        *b++ = '-', o = -o;
    itoa_u((uint32_t)o, b);
}

static void mark_dirty(void) { ui.dirty |= 1u; }
int ui_dirty(void) { return ui.dirty != 0; }

/* ------------------------------------------------------ the patterns --- */
static rs_pat_t *epat(void) { return &ac_set.seq.pat[ac_rs.pat % RS_NPAT]; }   /* the pattern playing: edited */
static int plen(void) { int n = epat()->len; return n < 1 ? 16 : n; }
static int is_drum(int t) { return t < RS_NDRUM; }
static int pat_empty(const rs_pat_t *p)
{
    int i;
    for (i = 0; i < RS_NDRUM; i++)
        if (p->on[i])
            return 0;
    for (i = 0; i < RS_NSTEP; i++)
        if ((p->bflag[i] & BF_GATE) != GT_REST)
            return 0;
    return p->acc == 0;
}
static int step_on(const rs_pat_t *p, int t, int s)
{
    if (is_drum(t))
        return (int)(p->on[t] >> s & 1u);
    if (t == RS_ACC)
        return (int)(p->acc >> s & 1u);
    return (p->bflag[s] & BF_GATE) != GT_REST;
}
static void say_track(int t, const char *b)
{
    char u[16];
    caps(u, AC_TRACK_NAME[t % NTRK], sizeof u);
    say(u, b);
}
static int note_default(int s)                   /* a note for a rest: the last note before it, or the key's */
{
    const rs_pat_t *p = epat();
    int i;
    for (i = s; i >= 0; i--)
        if ((p->bflag[i] & BF_GATE) == GT_NOTE)
            return p->note[i];
    return 36 + par_get(P_ROOT);
}

/* ------------------------------------------------------------ the knobs --- */
static int view_knob(int i)
{
    static const int DRUM_K[2][4] = {{K_SUB, K_PROB, K_SACC, K_LEN}, {K_TIME, K_SHUF, K_PAT, K_NONE}};
    static const int BASS_K[2][4] = {{K_NOTE, K_GATE, K_FLAG, K_LEN}, {K_TIME, K_SHUF, K_PAT, K_NONE}};
    static const int ACC_K[2][4] = {{K_SACC, K_NONE, K_NONE, K_LEN}, {K_TIME, K_SHUF, K_PAT, K_NONE}};
    static const int SETUP_K[SETUP_PAGES][4] = {{K_SET, P_THEME, P_LEDS, P_MIDI}, {P_MCH, P_TUNE, P_SYNC, P_DUO}};
    int t = ui.track, p = -1, sh = ui.shift & 1;
    i &= 3;
    switch (ui.view) {
    case V_PAT: p = ac_bank_param(t, sh, i); break;
    case V_STEP: return is_drum(t) ? DRUM_K[sh][i] : t == RS_BASS ? BASS_K[sh][i] : ACC_K[sh][i];
    case V_SOUND: p = ac_bank_param(t, ui.bpage[t] % ac_banks(t), i); break;
    case V_FX: p = ac_bank_param(RS_ACC, ui.fxpage % ac_banks(RS_ACC), i); break;
    case V_SONG: return i == 0 ? K_CPAT : i == 1 ? K_CHON : K_NONE;
    case V_SETUP: return SETUP_K[ui.setpage % SETUP_PAGES][i];
    default: break;
    }
    return p < 0 ? K_NONE : p;
}

static int knob_get(int k)
{
    const rs_pat_t *p = epat();
    int s = ui.step % RS_NSTEP, t = ui.track;
    switch (k) {
    case K_SUB: return is_drum(t) ? rs_sub(p, t, s) : 1;
    case K_PROB: return is_drum(t) ? rs_prob(p, t, s) : 0;
    case K_SACC: return t == RS_BASS ? (p->bflag[s] & BF_ACC) != 0 : (int)(p->acc >> s & 1u);
    case K_LEN: return plen();
    case K_TIME: return p->time;
    case K_SHUF: return p->shuffle;
    case K_PAT: return ac_rs.queued >= 0 ? ac_rs.queued : ac_rs.pat;
    case K_NOTE: return p->note[s];
    case K_GATE: return p->bflag[s] & BF_GATE;
    case K_FLAG: return (p->bflag[s] >> 2) & 3;
    case K_CPAT: return ui.ent < ac_set.seq.chain_n ? ac_set.seq.chain[ui.ent] : ac_rs.pat;
    case K_CHON: return ac_rs.chain_on;
    case K_SET: return proj.set;
    case K_NONE: return 0;
    default: return par_get(k);
    }
}

static void knob_range(int k, int *lo, int *hi)
{
    *lo = 0;
    switch (k) {
    case K_SUB: *lo = 1, *hi = 4; break;
    case K_PROB: *hi = 3; break;
    case K_SACC: case K_CHON: *hi = 1; break;
    case K_LEN: *lo = 1, *hi = RS_NSTEP; break;
    case K_TIME: *hi = RS_NTIME - 1; break;
    case K_SHUF: *hi = 100; break;
    case K_PAT: case K_CPAT: *hi = RS_NPAT - 1; break;
    case K_NOTE: *hi = 127; break;
    case K_GATE: *hi = 2; break;
    case K_FLAG: *hi = 3; break;
    case K_SET: *hi = AC_NSET - 1; break;
    case K_NONE: *hi = 0; break;
    default: *lo = ac_param_info(k)->lo, *hi = ac_param_info(k)->hi; break;
    }
}

static const char *knob_label(int k) { return k >= K_SUB ? (k < K_NONE ? K_LABEL[k - K_SUB] : "") : ac_param_info(k)->name; }

static void knob_text(int k, char *b)
{
    static const char *const GATE[3] = {"Rest", "Note", "Tie"};
    static const char *const FLAG[4] = {"-", "Acc", "Slide", "Both"};
    int v = knob_get(k), t = ui.track, s = ui.step % RS_NSTEP;
    b[0] = 0;
    switch (k) {
    case K_SUB: case K_PROB:
        if (!is_drum(t) || !step_on(epat(), t, s))
            scpy(b, "-");
        else if (k == K_SUB)
            itoa_u((uint32_t)v, scpy(b, "x"));
        else
            scpy(b, RS_PROB_NAME[v & 3]);
        break;
    case K_SACC: scpy(b, v ? "On" : "Off"); break;
    case K_LEN: itoa_u((uint32_t)v, b); break;
    case K_TIME: scpy(b, RS_TIME_NAME[(unsigned)v % RS_NTIME]); break;
    case K_SHUF: scpy(itoa_u((uint32_t)(50 + v / 4), b), "%"); break;
    case K_PAT: case K_CPAT:
        if (k == K_CPAT && ui.ent >= ac_set.seq.chain_n)
            scpy(b, "Add");
        else
            itoa_u((uint32_t)v + 1u, b);
        break;
    case K_NOTE:
        if ((epat()->bflag[s] & BF_GATE) == GT_REST)
            scpy(b, "--");
        else if ((epat()->bflag[s] & BF_GATE) == GT_TIE)
            scpy(b, "Tie");
        else
            note_name(v, b);
        break;
    case K_GATE: scpy(b, GATE[v % 3]); break;
    case K_FLAG: scpy(b, FLAG[v & 3]); break;
    case K_CHON: scpy(b, !ac_set.seq.chain_n ? "Empty" : v ? "On" : "Off"); break;
    case K_SET: itoa_u((uint32_t)v + 1u, b); break;
    case K_NONE: break;
    default: ac_param_text(k, v, b); break;
    }
}

static void set_change(int s)
{
    int was;
    s = (s % AC_NSET + AC_NSET) % AC_NSET;
    if (s == proj.set)
        return;
    if ((ui.dirty & 1u) && plat_ms() > ui.discard_until) {   /* the set's changes, not the device's */
        ui.discard_until = plat_ms() + 2500u;
        say("NOT SAVED:", "TURN AGAIN TO DROP");
        ui.msg_until = ui.discard_until;
        return;
    }
    was = ac_playing;
    set_open(s);
    if (was)                                     /* playing: the next set from its top */
        ac_play();
    ui.dirty &= 2u;
    ui.discard_until = 0;
    ui.step = ui.ent = ui.page = 0;
    ui.mutes = 0;
    {
        char t[16];
        caps(t, ac_set.name, sizeof t);
        say(t, set_saved(s) ? "SAVED" : "AS IT CAME");
    }
}

static void knob_set(int k, int v)
{
    int lo, hi, t = ui.track, s = ui.step % RS_NSTEP;
    rs_pat_t *p = epat();
    knob_range(k, &lo, &hi);
    v = v < lo ? lo : v > hi ? hi : v;
    if (v == knob_get(k) && !(k == K_CPAT && ui.ent >= ac_set.seq.chain_n))
        return;
    switch (k) {
    case K_SUB:
        if (!is_drum(t))
            return;
        rs_set_sub(p, t, s, v);
        p->on[t] |= 1u << s;
        break;
    case K_PROB:
        if (!is_drum(t))
            return;
        rs_set_prob(p, t, s, v);
        p->on[t] |= 1u << s;
        break;
    case K_SACC:
        if (t == RS_BASS)
            p->bflag[s] = (uint8_t)(v ? p->bflag[s] | BF_ACC : p->bflag[s] & ~BF_ACC);
        else
            p->acc = v ? p->acc | 1u << s : p->acc & ~(1u << s);
        break;
    case K_LEN:
        p->len = (uint8_t)v;
        if (ui.step >= v)
            ui.step = (uint8_t)(v - 1);
        if (v <= 16)
            ui.page = 0;
        break;
    case K_TIME: p->time = (uint8_t)v; break;
    case K_SHUF: p->shuffle = (uint8_t)v; break;
    case K_PAT: {
        char u[16];
        ac_pick(v, 0);
        itoa_u((uint32_t)v + 1u, scpy(u, "PATTERN "));
        say(u, ac_playing ? "NEXT" : 0);
        return;
    }
    case K_NOTE:
        p->note[s] = (uint8_t)v;
        if ((p->bflag[s] & BF_GATE) == GT_REST)
            p->bflag[s] = (uint8_t)((p->bflag[s] & ~BF_GATE) | GT_NOTE);
        break;
    case K_GATE: p->bflag[s] = (uint8_t)((p->bflag[s] & ~BF_GATE) | (unsigned)v); break;
    case K_FLAG: p->bflag[s] = (uint8_t)((p->bflag[s] & BF_GATE) | (unsigned)v << 2); break;
    case K_CPAT: {
        rs_set_t *q = &ac_set.seq;
        if (ui.ent >= q->chain_n) {              /* the slot after the last: a new entry */
            if (q->chain_n >= RS_NCHAIN)
                return;
            ui.ent = q->chain_n++;
        }
        q->chain[ui.ent] = (uint8_t)v;
        break;
    }
    case K_CHON:
        if (!ac_set.seq.chain_n) {
            say("NO CHAIN", "EDIT ADDS A PATTERN");
            return;
        }
        ac_chain(v);
        return;
    case K_SET: set_change(v); return;
    case K_NONE: return;
    default:
        par_put(k, v);
        if (k >= P_NSET) {                       /* the device's (theme, MIDI, sync...): not the set's */
            ui.dirty |= 2u;
            return;
        }
        break;
    }
    mark_dirty();
}

static uint8_t accel_off;              /* the host simulator's "spin": exact steps */
static int32_t accel(int role, int32_t s, int range)
{
    uint32_t now = plat_ms(), dt = now - ui.enc_t[role], a = (uint32_t)(s < 0 ? -s : s), m;
    ui.enc_t[role] = now;
    if (!a)
        return s;
    if (a > 1)
        dt /= a;
    ui.enc_run[role] = (uint8_t)(dt < 60u ? (ui.enc_run[role] + a > 255u ? 255u : ui.enc_run[role] + a) : a);
    if (range <= 24 || accel_off || ui.enc_run[role] < 4u)
        return s;
    m = dt < 12u ? 8u : dt < 25u ? 5u : dt < 45u ? 3u : 1u;
    if (range < 100 && m > 3u)
        m = 3u;
    return s * (int32_t)m;
}

static void turn(int role, int k, int32_t e)
{
    int lo, hi;
    if (!e || k == K_NONE)
        return;
    if (k == K_NOTE && (epat()->bflag[ui.step % RS_NSTEP] & BF_GATE) == GT_REST) {
        knob_set(K_NOTE, note_default(ui.step));
        return;
    }
    knob_range(k, &lo, &hi);
    knob_set(k, knob_get(k) + accel(role, e, hi - lo));
}

/* ------------------------------------------------------------ the pages --- */
static void set_view(int v)
{
    char t[16], u[16];
    ui.view = (uint8_t)v;
    ui.help = 0;
    caps(t, VIEW_NAME[v], sizeof t);
    if (v == V_SOUND) {
        caps(u, ac_bank_name(ui.track, ui.bpage[ui.track] % ac_banks(ui.track)), sizeof u);
        say(t, u);
    } else if (v == V_FX) {
        caps(u, ac_bank_name(RS_ACC, ui.fxpage % ac_banks(RS_ACC)), sizeof u);
        say(t, u);
    } else {
        say(t, v == V_SETUP && ui.setpage ? "DEVICE" : 0);
    }
    ui.msg_until = plat_ms() + 700u;
}

static void play_toggle(int restart)
{
    if (ac_playing && !restart) {
        ac_stop();
        say("STOP", 0);
    } else {
        ac_play();
        say("PLAY", restart ? "FROM THE TOP" : 0);
    }
}

static void pick(int pat, int now)
{
    char t[24], *e;
    ac_pick(pat, now);
    e = itoa_u((uint32_t)pat + 1u, scpy(t, "PATTERN "));
    (void)e;
    say(t, !ac_playing ? 0 : now ? "NOW" : "NEXT");
}

static void set_track(int t)
{
    ui.track = (uint8_t)(t < 0 ? 0 : t >= NTRK ? NTRK - 1 : t);
    say_track(ui.track, 0);
    ui.msg_until = plat_ms() + 600u;
}

static void roll(void)
{
    char t[16];
    if (ui.track != RS_BASS) {
        say("ROLL", "PICK THE BASS FIRST");
        return;
    }
    ui.seed = ui.seed * 1664525u + 1013904223u + plat_ms();
    rs_roll_bass(epat(), par_get(P_ROOT), ui.seed);
    mark_dirty();
    itoa_u((uint32_t)ac_rs.pat + 1u, scpy(t, "PATTERN "));
    say("BASS ROLLED", t);
}

static void pat_copy(void)
{
    int b = ac_rs.pat, i;
    char t[16];
    for (i = 1; i < RS_NPAT; i++) {
        int d = (b + i) % RS_NPAT;
        if (pat_empty(&ac_set.seq.pat[d])) {
            ac_set.seq.pat[d] = ac_set.seq.pat[b];
            mark_dirty();
            itoa_u((uint32_t)d + 1u, scpy(t, "TO PATTERN "));
            say("COPIED", t);
            return;
        }
    }
    say("NOT COPIED", "NO EMPTY PATTERN");
}

static void track_clear(void)
{
    rs_clear(epat(), ui.track);
    mark_dirty();
    say_track(ui.track, "CLEARED");
}

static void chain_add(void)
{
    rs_set_t *q = &ac_set.seq;
    char t[16];
    if (q->chain_n >= RS_NCHAIN) {
        say("CHAIN FULL", 0);
        return;
    }
    q->chain[q->chain_n] = (uint8_t)ac_rs.pat;
    ui.ent = q->chain_n++;
    mark_dirty();
    itoa_u((uint32_t)ac_rs.pat + 1u, scpy(t, "PATTERN "));
    say("CHAIN +", t);
}

static void chain_drop(void)
{
    rs_set_t *q = &ac_set.seq;
    if (!q->chain_n)
        return;
    q->chain_n--;
    if (ui.ent > q->chain_n)
        ui.ent = q->chain_n;
    if (!q->chain_n && ac_rs.chain_on)
        ac_chain(0);
    mark_dirty();
    say("CHAIN -", 0);
}

static void set_mutes(uint32_t m)
{
    int t;
    ui.mutes = (uint8_t)m;
    for (t = 0; t < NTRK; t++)
        ac_mute(t, ui.mutes >> t & 1u);
}

static void tap(void)
{
    uint32_t now = plat_ms(), i;
    char t[16];
    if (ui.taps && now - ui.tap_t[(ui.taps - 1) & 3] > 2000u)
        ui.taps = 0;
    ui.tap_t[ui.taps & 3] = now;
    ui.taps++;
    if (ui.taps >= 2) {
        uint32_t n = ui.taps > 4 ? 3 : ui.taps - 1u, sum = 0;
        for (i = 0; i < n; i++)
            sum += ui.tap_t[(ui.taps - 1 - i) & 3] - ui.tap_t[(ui.taps - 2 - i) & 3];
        if (sum) {
            par_put(P_TEMPO, (int)((60000u * n + sum / 2) / sum));
            mark_dirty();
        }
    }
    ac_param_text(P_TEMPO, par_get(P_TEMPO), t);
    say("TAP", t);
}

static void gm_open(void);
static void button(int b, int shift)
{
    int i;
    if (b == B_ENV && ui.view == V_SOUND) {
        ui.bpage[ui.track] = (uint8_t)((ui.bpage[ui.track] + 1) % ac_banks(ui.track));
        set_view(V_SOUND);
        return;
    }
    if (b == B_LFO && ui.view == V_FX) {
        ui.fxpage = (uint8_t)((ui.fxpage + 1) % ac_banks(RS_ACC));
        set_view(V_FX);
        return;
    }
    if (b == B_GLO && ui.view == V_SETUP) {
        ui.setpage = (uint8_t)((ui.setpage + 1) % SETUP_PAGES);
        set_view(V_SETUP);
        return;
    }
    if (b == B_HOME && shift) {                  /* SEL + HOME: SQUELCH */
        ui.btn_used |= 1u << B_SEL;
        gm_open();
        return;
    }
    for (i = 0; i < NVIEWS; i++)
        if (VIEW_BTN[i] == b) {
            set_view(i);
            return;
        }
    switch (b) {
    case B_PLAY: play_toggle(shift); break;
    case B_REC:
        if (shift) {
            roll();
            break;
        }
        ui.rec ^= 1u;
        say("REC", !ui.rec ? "OFF" : ui.track == RS_BASS ? "THE KEYS PLAY NOTES" : "TAP THE TRACK IN");
        break;
    case B_EDIT:
        if (ui.view == V_SONG) {
            if (shift)
                chain_drop();
            else
                chain_add();
        } else if (shift) {
            track_clear();
        } else {
            pat_copy();
        }
        break;
    case B_FX:
        if (!ac_set.seq.chain_n) {
            say("NO CHAIN", "SONG: EDIT ADDS");
        } else {
            int on = !ac_rs.chain_on;
            ac_chain(on);
            say("CHAIN", on ? "ON" : "OFF");
        }
        break;
    case B_OCTDN: case B_OCTUP: {
        int d = b == B_OCTUP ? 1 : -1;
        char t[8];
        if (shift) {                             /* SEL + OCT: the keys' octave */
            proj.oct = (int8_t)(proj.oct + d < -3 ? -3 : proj.oct + d > 3 ? 3 : proj.oct + d);
            t[0] = (char)(proj.oct < 0 ? '-' : '+'), t[1] = (char)('0' + (proj.oct < 0 ? -proj.oct : proj.oct)), t[2] = 0;
            say("KEYS OCTAVE", proj.oct ? t : "0");
            break;
        }
        rs_shift(epat(), ui.track, d);           /* the track a step later / earlier */
        mark_dirty();
        say_track(ui.track, d > 0 ? "SHIFT >" : "< SHIFT");
        break;
    }
    case B_SAVE: {
        int rc = project_save();
        if (rc == 0) {
            char t[16];
            ui.dirty = 0;
            ui.saves++;
            caps(t, ac_set.name, sizeof t);
            say("SAVED", t);
        } else {
            say("NOT SAVED", "FLASH ERROR");
        }
        break;
    }
    default: break;
    }
}

/* the keys */
static const uint8_t WHITE_KEY[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};
static const uint8_t BLACK_KEY[11] = {1, 3, 5, 8, 10, 13, 15, 17, 20, 22, 25};
static int white_of(int k) { int i; for (i = 0; i < 16; i++) if (WHITE_KEY[i] == k) return i; return -1; }
static int black_of(int k) { int i; for (i = 0; i < 11; i++) if (BLACK_KEY[i] == k) return i; return -1; }
static int key_to_note(int k)
{
    int n = 41 + k + 12 * proj.oct;              /* F2: the bass's range */
    return n < 0 ? 0 : n > 127 ? 127 : n;
}

/* a bass note from a key or MIDI: with REC, written (at the step playing, or at the cursor, which moves on) */
static void bass_note(int n)
{
    if (ui.rec) {
        rs_pat_t *p = epat();
        int s = ac_playing && ac_rs.step >= 0 ? ac_rs.step : ui.step % RS_NSTEP;
        p->note[s] = (uint8_t)n;
        p->bflag[s] = (uint8_t)((p->bflag[s] & ~BF_GATE) | GT_NOTE);
        if (!ac_playing)
            ui.step = (uint8_t)((ui.step + 1) % plen());
        mark_dirty();
        if (ac_playing)
            return;                              /* heard when the pattern comes round */
    }
    ac_key(n, 1);
}

static void toggle_step(int s)
{
    rs_pat_t *p = epat();
    int t = ui.track, on;
    if (s >= plen())
        return;
    ui.step = (uint8_t)s;
    if (is_drum(t)) {
        p->on[t] ^= 1u << s;
        on = (int)(p->on[t] >> s & 1u);
        if (on && !ac_playing)
            ac_hit(t, (int)(p->acc >> s & 1u) ? 127 : 100);
    } else if (t == RS_ACC) {
        p->acc ^= 1u << s;
    } else {
        int g = p->bflag[s] & BF_GATE;
        if (g == GT_REST)
            p->note[s] = (uint8_t)note_default(s);
        p->bflag[s] = (uint8_t)((p->bflag[s] & ~BF_GATE) | (g == GT_REST ? GT_NOTE : GT_REST));
    }
    mark_dirty();
}

static void key_down(int k)
{
    int w = white_of(k), b = black_of(k);
    if (ui.fxwin) {                              /* FX held: black keys 1-8 mute, white keys 1-8 solo */
        if (b >= 0 && b < NTRK) {
            set_mutes(ui.mutes ^ (1u << b));
        } else if (w >= 0 && w < NTRK) {
            uint32_t solo = 0xFFu & ~(1u << w);
            set_mutes(ui.mutes == solo ? 0u : solo);
        }
        return;
    }
    if ((ui.btn >> B_EDIT & 1u) && w >= 0) {     /* EDIT held + white keys: the step loop */
        int s = ui.page * 16 + w;
        ui.btn_used |= 1u << B_EDIT;
        ui.loop_used = 1;
        if (ui.loop_a < 0) {
            ui.loop_a = (int8_t)s;
            ac_loop(s, 1);
            say("LOOP", "STEP");
        } else {
            int a = ui.loop_a < s ? ui.loop_a : s, n = (ui.loop_a < s ? s - ui.loop_a : ui.loop_a - s) + 1;
            char t[16];
            ac_loop(a, n);
            itoa_u((uint32_t)n, scpy(t, "STEPS: "));
            say("LOOP", t);
        }
        return;
    }
    if (ui.btn >> B_SEL & 1u) {                  /* SEL + a white key: the pattern */
        ui.btn_used |= 1u << B_SEL;
        if (w >= 0)
            pick(w, 0);
        return;
    }
    if (ui.rec && ui.track == RS_BASS) {         /* REC on the bass: every key a note */
        int n = key_to_note(k);
        ui.key_note[k] = (uint8_t)(n + 1);
        bass_note(n);
        return;
    }
    if (b >= 0) {
        if (b < NTRK) {
            set_track(b);
        } else if (b == 8) {
            ui.page = (uint8_t)(plen() > 16 ? !ui.page : 0);
            say("STEPS", ui.page ? "17-32" : "1-16");
        } else if (b == 9) {
            ui.fill = 1;
            ac_fill(1);
        } else {
            tap();
        }
        return;
    }
    if (w < 0)
        return;
    if (ui.rec && ac_playing && ac_rs.step >= 0) {   /* REC, playing: the track on the step playing */
        rs_pat_t *p = epat();
        int s = ac_rs.step, t = ui.track;
        if (is_drum(t)) {
            p->on[t] |= 1u << s;
            ac_hit(t, 100);
        } else {
            p->acc |= 1u << s;
        }
        mark_dirty();
        return;
    }
    toggle_step(ui.page * 16 + w);
}

static void key_up(int k)
{
    if (ui.key_note[k]) {
        ac_key(ui.key_note[k] - 1, 0);
        ui.key_note[k] = 0;
    }
    if (black_of(k) == 9 && ui.fill) {
        ui.fill = 0;
        ac_fill(0);
    }
}

static void midi_in(void)
{
    uint32_t pkt;
    while (plat_midi_in(&pkt)) {
        uint32_t st = (pkt >> 8) & 0xFFu, n = (pkt >> 16) & 0x7Fu, vel = pkt >> 24;
        uint32_t bch = (uint32_t)par_get(P_MCH) & 15u;
        if ((st & 15u) == bch && bch != 9u && (st & 0xF0u) == 0x90u && vel) {
            ui.midi_held[n] = 1;
            bass_note((int)n);
        } else if ((st & 15u) == bch && bch != 9u && ((st & 0xF0u) == 0x80u || (st & 0xF0u) == 0x90u)) {
            if (ui.midi_held[n]) {
                ac_key((int)n, 0);
                ui.midi_held[n] = 0;
            }
        } else {
            ac_midi_in(st, n, vel);              /* the clock, and the drums on channel 10 */
        }
    }
}

#define HELP_HOLD 900u
#define RESET_HOLD 1500u
static void help_tick(uint32_t btn, uint32_t keys)
{
    uint32_t now = plat_ms();
    int i;
    if (ui.help) {
        uint32_t m = 1u << (ui.help - 1);
        if (btn != m || keys || (int32_t)(ui.turn_t - ui.down_t[ui.help - 1]) > 0)
            ui.help = 0;
        return;
    }
    if (!btn || (btn & (btn - 1u)) || keys)
        return;
    for (i = 0; i < NB; i++)
        if (btn == 1u << i && i != B_PLAY && i != B_FX && i != B_SEL && i != B_EDIT && !(ui.btn_used & btn) &&
            now - ui.down_t[i] >= HELP_HOLD && (int32_t)(ui.turn_t - ui.down_t[i]) <= 0) {
            ui.help = (uint8_t)(i + 1);
            ui.btn_used |= btn;
        }
}

/* REMOTE (SEL + GLO): the panel plays RTM-8 in the browser over USB MIDI, and the FM-1 goes quiet, as on HYP-1,
 * GRAV-1 and BIT-1. On channel 16: the keys are notes 48 + k, the buttons CC 102 + b (127 down, 0 up), the
 * knobs CC 85 + role (64 + detents), MASTER CC 7, and CC 116 says hello every second. The browser answers with
 * its lights the same way (notes and CC 102 + b) and CC 117, so the panel lights as the emulator's does.
 * SEL + GLO again: back (playing again if it was). Not in the browser's own build. */
#define RM_ST_NOTE 0x9Fu
#define RM_ST_OFF 0x8Fu
#define RM_ST_CC 0xBFu
#define RM_KEY0 48u
#define RM_BTN0 102u
#define RM_ENC0 85u
#define RM_MASTER 7u
#define RM_HELLO 116u
#define RM_ACK 117u
static struct {
    uint8_t on, link, was_playing;
    uint32_t btn, keys, ign_b, ign_k;
    uint32_t lit_b, lit_k;
    uint32_t hello_t, rx_t;
    int master;
} rm;
int ui_remote(void) { return rm.on; }

static void text_c(int32_t cx, int32_t y, const felucca_font_t *f, const char *s, uint16_t c);
static void rm_out(uint32_t st, uint32_t d1, uint32_t d2) { plat_midi_out(st >> 4 | st << 8 | d1 << 16 | d2 << 24); }

static void rm_draw(void)
{
    lcd_fill(0, 0, 240, 240, K_BG);
    cv_begin(240, 120, K_BG);
    text_c(120, 4, &FONT_L, "REMOTE", K_ACC);
    text_c(120, 44, &FONT_S, rm.link ? "PLAYING THE BROWSER" : "WAITING FOR THE BROWSER", rm.link ? K_COLD : K_DIM);
    text_c(120, 66, &FONT_XS, "USB MIDI  //  CHANNEL 16", K_DIM);
    text_c(120, 96, &FONT_S, "SEL + GLO: BACK", K_TEXT);
    cv_blit(0, 60);
}

#ifndef EN_WEB
static void rm_enter(void)
{
    int e;
    memset(&rm, 0, sizeof rm);
    rm.on = 1;
    rm.was_playing = ac_playing;
    rm.ign_b = plat_buttons();
    rm.ign_k = plat_keys();
    rm.hello_t = plat_ms() - 1000u;
    rm.master = -1;
    for (e = 0; e < NE; e++)
        (void)plat_enc(e);
    ac_remote(1);                                /* silent, stopped, no MIDI out of its own */
    plat_leds(0, 0);
    rm_draw();
}
#endif

static void rm_leave(void)
{
    uint32_t i;
    for (i = 0; i < NB; i++)
        if (rm.btn >> i & 1u)
            rm_out(RM_ST_CC, RM_BTN0 + i, 0);
    for (i = 0; i < NKEYS; i++)
        if (rm.keys >> i & 1u)
            rm_out(RM_ST_OFF, RM_KEY0 + i, 0);
    rm_out(RM_ST_CC, RM_HELLO, 0);
    rm.on = 0;
    ac_remote(0);
    if (rm.was_playing)
        ac_play();
    ui.btn = plat_buttons();
    ui.keys = plat_keys();
    ui.btn_used = ui.btn;
    ui.act_t = plat_ms();
    ui.sig[0] = ui.sig[1] = ui.sig[2] = 0;
    lcd_fill(0, 0, 240, 240, K_BG);
    say("REMOTE", "OFF");
}

static void rm_tick(void)
{
    uint32_t b = plat_buttons(), k = plat_keys(), now = plat_ms(), ch, i, pkt;
    int e;
    while (plat_midi_in(&pkt)) {
        uint32_t st = (pkt >> 8) & 0xFFu, n = (pkt >> 16) & 0x7Fu, v = pkt >> 24;
        if (st == RM_ST_NOTE || st == RM_ST_OFF) {
            if (n >= RM_KEY0 && n < RM_KEY0 + NKEYS) {
                uint32_t m = 1u << (n - RM_KEY0);
                rm.lit_k = st == RM_ST_NOTE && v ? rm.lit_k | m : rm.lit_k & ~m;
            }
        } else if (st == RM_ST_CC) {
            if (n >= RM_BTN0 && n < RM_BTN0 + NB) {
                uint32_t m = 1u << (n - RM_BTN0);
                rm.lit_b = v ? rm.lit_b | m : rm.lit_b & ~m;
            } else if (n == RM_ACK) {
                rm.rx_t = now;
                if (!rm.link) {
                    rm.link = 1;
                    rm_draw();
                }
                if (!v)
                    rm.lit_b = rm.lit_k = 0;
            }
        }
    }
    if (rm.link && now - rm.rx_t > 3000u) {
        rm.link = 0;
        rm.lit_b = rm.lit_k = 0;
        rm_draw();
    }
    if ((b >> B_SEL & 1u) && (b >> B_GLO & 1u) && !((rm.ign_b | rm.btn) >> B_GLO & 1u)) {
        rm_leave();
        return;
    }
    rm.ign_b &= b;
    rm.ign_k &= k;
    b &= ~rm.ign_b;
    k &= ~rm.ign_k;
    if (b >> B_GLO & 1u && b >> B_SEL & 1u)
        b &= ~(1u << B_GLO);
    ch = b ^ rm.btn;
    for (i = 0; i < NB; i++)
        if (ch >> i & 1u)
            rm_out(RM_ST_CC, RM_BTN0 + i, b >> i & 1u ? 127u : 0u);
    rm.btn = b;
    ch = k ^ rm.keys;
    for (i = 0; i < NKEYS; i++)
        if (ch >> i & 1u) {
            if (k >> i & 1u)
                rm_out(RM_ST_NOTE, RM_KEY0 + i, 100u);
            else
                rm_out(RM_ST_OFF, RM_KEY0 + i, 0u);
        }
    rm.keys = k;
    for (e = 0; e < NE; e++) {
        int32_t d = plat_enc(e);
        if (d)
            rm_out(RM_ST_CC, RM_ENC0 + (uint32_t)e, (uint32_t)(64 + (d > 63 ? 63 : d < -63 ? -63 : d)));
    }
    {
        int m = (int)(plat_master() >> 5);
        if (m > 127)
            m = 127;
        if (rm.master < 0 || m - rm.master > 1 || rm.master - m > 1 || ((m == 0 || m == 127) && m != rm.master)) {
            rm.master = m;
            rm_out(RM_ST_CC, RM_MASTER, (uint32_t)m);
        }
    }
    if (now - rm.hello_t >= 1000u) {
        rm.hello_t = now;
        rm_out(RM_ST_CC, RM_HELLO, 127u);
    }
}

/* ------------------------------------------------------------- input --- */
static void input(void)
{
    uint32_t btn = plat_buttons(), keys = plat_keys(), ch, i;
    int32_t e;
    const int shift = (int)(btn >> B_SEL & 1u);
    if (rm.on)
        return;
    ch = btn ^ ui.btn;
    ui.btn = btn;
    for (i = 0; i < NB; i++) {
        uint32_t m = 1u << i;
        if (!(ch & m))
            continue;
        if (btn & m) {
            ui.btn_used &= ~m;
            ui.down_t[i] = plat_ms();
            if (i == B_GLO && shift) {            /* SEL + GLO: remote */
                ui.btn_used |= m | 1u << B_SEL;
                ui.btn = btn;
                ui.keys = keys;
                ui.help = 0;
#ifndef EN_WEB
                rm_enter();
                return;
#else
                continue;
#endif
            }
            if (i == B_SAVE)
                ui.reset_done = 0;
            if (i == B_EDIT) {
                ui.loop_a = -1;
                ui.loop_used = 0;
            }
            if (i != B_SEL && shift)              /* SEL as a shift: what it shifts acts now, and SEL does nothing */
                ui.btn_used |= 1u << B_SEL;
            if (i == B_PLAY) {
                button((int)i, shift);
                ui.btn_used |= m;
            }
        } else {
            if (i == B_EDIT && ui.loop_used) {    /* the step loop lets go with EDIT */
                ac_loop(0, 0);
                ui.loop_used = 0;
                ui.loop_a = -1;
                say("LOOP", "OFF");
            }
            if (!(ui.btn_used & m))
                button((int)i, i != B_SEL && (ui.btn >> B_SEL & 1u));
        }
    }
    ch = keys ^ ui.keys;
    ui.keys = keys;
    for (i = 0; i < NKEYS; i++) {
        if ((ch & keys) >> i & 1u) {
            if (btn >> B_FX & 1u)
                ui.btn_used |= 1u << B_FX;
            key_down((int)i);
        } else if ((ch & ~keys) >> i & 1u) {
            key_up((int)i);
        }
    }
    if (btn || keys || ch)
        ui.act_t = plat_ms();
    midi_in();
    if ((btn >> B_FX & 1u) && !ui.fxwin && plat_ms() - ui.down_t[B_FX] >= 350u && !(btn & ~(1u << B_FX))) {
        ui.fxwin = 1;                            /* FX held: the mutes */
        ui.btn_used |= 1u << B_FX;
    }
    if (!(btn >> B_FX & 1u) && ui.fxwin) {
        ui.fxwin = 0;
        ui.sig[1] = 0;
    }
    if ((e = plat_enc(EN_SELECT)) != 0) {
        int d = e > 0 ? 1 : -1;
        if ((btn >> B_HOME & 1u) || ui.view == V_PAT) {     /* HOME held, or on Pattern: the tempo */
            char t[16];
            turn(EN_SELECT, P_TEMPO, e);
            mark_dirty();
            if (btn >> B_HOME & 1u)
                ui.btn_used |= 1u << B_HOME;
            ac_param_text(P_TEMPO, par_get(P_TEMPO), t);
            say("TEMPO", t);
        } else if (ui.view == V_STEP) {
            int len = plen();
            ui.step = (uint8_t)(((ui.step + e) % len + len) % len);
            ui.page = (uint8_t)(ui.step >= 16);
        } else if (ui.view == V_SONG) {
            int n = ac_set.seq.chain_n < RS_NCHAIN ? ac_set.seq.chain_n + 1 : RS_NCHAIN;
            ui.ent = (uint8_t)(((ui.ent + e) % n + n) % n);
        } else if (ui.view == V_SOUND) {
            int n = ac_banks(ui.track);
            ui.bpage[ui.track] = (uint8_t)((ui.bpage[ui.track] + d + n) % n);
            set_view(V_SOUND);
        } else if (ui.view == V_FX) {
            int n = ac_banks(RS_ACC);
            ui.fxpage = (uint8_t)((ui.fxpage + d + n) % n);
            set_view(V_FX);
        } else if (ui.view == V_SETUP) {
            ui.setpage = (uint8_t)((ui.setpage + d + SETUP_PAGES) % SETUP_PAGES);
            set_view(V_SETUP);
        }
        ui.turn_t = plat_ms();
    }
    if ((e = plat_enc(EN_ALGO)) != 0) {
        set_track((int)ui.track + (int)e);
        ui.turn_t = plat_ms();
    }
    if ((e = plat_enc(EN_PRESET)) != 0) {         /* the pattern: queued (SEL: now) */
        int base = ac_rs.queued >= 0 ? ac_rs.queued : ac_rs.pat;
        pick((base + (e > 0 ? 1 : -1) + RS_NPAT) % RS_NPAT, shift);
        if (shift)
            ui.btn_used |= 1u << B_SEL;
        ui.turn_t = plat_ms();
    }
    if ((btn >> B_SAVE & 1u) && !ui.reset_done && ui.view == V_SETUP && plat_ms() - ui.down_t[B_SAVE] > RESET_HOLD) {
        ui.reset_done = 1;
        ui.btn_used |= 1u << B_SAVE;
        ui.help = 0;
        set_recipe();
        ui.step = ui.ent = ui.page = 0;
        say("AS IT CAME", "(SAVE TO KEEP)");
        mark_dirty();
    }
    ui.shift = (uint8_t)(shift && (ui.view == V_PAT || ui.view == V_STEP));
    for (i = 0; i < 4; i++)
        if ((e = plat_enc(EN_K1 + (int)i)) != 0) {
            if (ui.shift)                        /* a knob turned under SEL: SEL's let go does nothing */
                ui.btn_used |= 1u << B_SEL;
            turn(EN_K1 + (int)i, view_knob((int)i), e);
            ui.touched = (int8_t)i;
            ui.touch_until = plat_ms() + 1200u;
            ui.act_t = ui.turn_t = plat_ms();
        }
    help_tick(btn, keys);
}

/* three bands: the header (28 px), the main (144), the knobs (68) */
#define HDR_H 28
#define MAIN_Y 28
#define MAIN_H 144
#define KNB_Y 172
#define KNB_H 68

static uint32_t hash(uint32_t h, uint32_t v) { return (h ^ v) * 16777619u; }

static void cv_round(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r, uint16_t c)
{
    static const uint8_t IN[7][6] = {{0}, {1}, {1, 0}, {2, 1, 0}, {2, 1, 0, 0}, {3, 2, 1, 0, 0}, {4, 2, 1, 1, 0, 0}};
    int32_t j;
    if (r > 6)
        r = 6;
    if (r > h / 2)
        r = h / 2;
    cv_rect(x, y + r, w, h - 2 * r, c);
    for (j = 0; j < r; j++) {
        int32_t d = IN[r][j];
        cv_rect(x + d, y + j, w - 2 * d, 1, c);
        cv_rect(x + d, y + h - 1 - j, w - 2 * d, 1, c);
    }
}
static void box(int32_t x, int32_t y, int32_t w, int32_t h, int32_t t, uint16_t c)
{
    cv_rect(x, y, w, t, c);
    cv_rect(x, y + h - t, w, t, c);
    cv_rect(x, y, t, h, c);
    cv_rect(x + w - t, y, t, h, c);
}

static void text_c(int32_t cx, int32_t y, const felucca_font_t *f, const char *s, uint16_t c)
{
    cv_text(cx - text_w(f, s) / 2, y, f, s, c);
}

static void px_blend(int32_t x, int32_t y, uint16_t c, uint32_t a)
{
    uint16_t *q;
    uint32_t bg;
    y += cv_oy;
    if ((uint32_t)x >= cv_w || y < cv_y0 || y >= cv_y1 || !a)
        return;
    q = &cv_px[(uint32_t)y * cv_w + (uint32_t)x];
    if (a >= 16u) {
        *q = swap16(c);
        return;
    }
    bg = swap16(*q);
    *q = swap16((uint32_t)(((((c >> 11) * a + (bg >> 11) * (16u - a)) >> 4) << 11) |
                           (((((c >> 5) & 63u) * a + ((bg >> 5) & 63u) * (16u - a)) >> 4) << 5) |
                           (((c & 31u) * a + (bg & 31u) * (16u - a)) >> 4)));
}

static void disc(float cx, float cy, float r, uint16_t c)
{
    int32_t x0 = (int32_t)fm_floorf(cx - r - 1.0f), x1 = (int32_t)(cx + r + 1.0f);
    int32_t y0 = (int32_t)fm_floorf(cy - r - 1.0f), y1 = (int32_t)(cy + r + 1.0f), x, y;
    for (y = y0; y <= y1; y++)
        for (x = x0; x <= x1; x++) {
            float dx = (float)x + 0.5f - cx, dy = (float)y + 0.5f - cy, d = fm_sqrtf(dx * dx + dy * dy);
            px_blend(x, y, c, (uint32_t)(fm_clampf(r - d + 0.5f, 0.0f, 1.0f) * 16.0f + 0.5f));
        }
}

static float turns(float y, float x)
{
    float ax = fm_fabsf(x), ay = fm_fabsf(y), a = ax < ay ? ax / (ay + 1e-9f) : ay / (ax + 1e-9f), s = a * a, r;
    r = ((-0.0464964749f * s + 0.15931422f) * s - 0.327622764f) * s * a + a;
    if (ay > ax)
        r = 1.57079637f - r;
    if (x < 0.0f)
        r = FM_PI - r;
    if (y < 0.0f)
        r = FM_TWO_PI - r;
    return r * (1.0f / FM_TWO_PI);
}

static void arc(int32_t cx, int32_t cy, int32_t r, float v, uint16_t track, uint16_t fill, uint16_t bg, int bipolar)
{
    const float thk = 3.4f, a0 = 0.375f, sweep = 0.75f;
    float ro = (float)r, ri = ro - thk, rm = ro - thk * 0.5f, fx = (float)cx + 0.5f, fy = (float)cy + 0.5f, lo, hi;
    int32_t x, y;
    v = fm_clampf(v, 0.0f, 1.0f);
    lo = bipolar ? (v < 0.5f ? v : 0.5f) : 0.0f;
    hi = bipolar ? (v < 0.5f ? 0.5f : v) : v;
    for (y = -r - 1; y <= r + 1; y++)
        for (x = -r - 1; x <= r + 1; x++) {
            float dx = (float)x, dy = (float)y, d = fm_sqrtf(dx * dx + dy * dy), t, a;
            a = fm_clampf(ro + 0.5f - d, 0.0f, 1.0f) * fm_clampf(d - ri + 0.5f, 0.0f, 1.0f);
            if (a <= 0.0f)
                continue;
            t = turns(dy, dx) - a0;
            if (t < 0.0f)
                t += 1.0f;
            t /= sweep;
            if (t > 1.0f)
                continue;
            px_blend(cx + x, cy + y, (t >= lo && t <= hi) ? fill : track, (uint32_t)(a * 16.0f + 0.5f));
        }
    {
        float e0 = a0 * FM_TWO_PI, e1 = (a0 + sweep) * FM_TWO_PI, ev = (a0 + sweep * v) * FM_TWO_PI;
        float el = (a0 + sweep * lo) * FM_TWO_PI;
        disc(fx + fm_cosf(e0) * rm - 0.5f, fy + fm_sinf(e0) * rm - 0.5f, thk * 0.5f, lo <= 0.0f && hi > 0.0f ? fill : track);
        disc(fx + fm_cosf(e1) * rm - 0.5f, fy + fm_sinf(e1) * rm - 0.5f, thk * 0.5f, hi >= 1.0f ? fill : track);
        if (hi > lo)
            disc(fx + fm_cosf(el) * rm - 0.5f, fy + fm_sinf(el) * rm - 0.5f, thk * 0.5f, fill);
        disc(fx + fm_cosf(ev) * rm - 0.5f, fy + fm_sinf(ev) * rm - 0.5f, thk * 0.5f + 1.3f, bg);
        disc(fx + fm_cosf(ev) * rm - 0.5f, fy + fm_sinf(ev) * rm - 0.5f, thk * 0.5f + 0.6f, fill);
    }
}

static uint16_t mix(uint16_t a, uint16_t b, int t)
{
    int r, g, bl;
    if (t <= 0)
        return a;
    if (t >= 16)
        return b;
    r = ((a >> 11) * (16 - t) + (b >> 11) * t) / 16;
    g = (((a >> 5) & 63) * (16 - t) + ((b >> 5) & 63) * t) / 16;
    bl = ((a & 31) * (16 - t) + (b & 31) * t) / 16;
    return (uint16_t)(r << 11 | g << 5 | bl);
}
static int q16(float x) { return x <= 0.0f ? 0 : x >= 1.0f ? 16 : (int)(x * 16.0f + 0.5f); }
static float knorm(int k)                        /* a parameter's value, 0..1 */
{
    int lo, hi;
    knob_range(k, &lo, &hi);
    return hi > lo ? (float)(knob_get(k) - lo) / (float)(hi - lo) : 0.0f;
}
static int blink(void) { return (int)(plat_ms() / 250u & 1u); }

static void col(int32_t x, int32_t y, int32_t yp, int32_t base, uint16_t line, uint16_t fill)
{
    int32_t a = y < yp ? y : yp, b = y < yp ? yp : y;
    if (base > y)
        cv_rect(x, y, 1, base - y, fill);
    cv_rect(x, a - 1, 1, b - a + 3, line);
}

/* a low-pass's response from its cutoff and resonance (0..1); four poles or two; a marker where the cutoff is now */
static void draw_filter(int32_t y0, int32_t h, float cut, float res, int poles, uint16_t c, float live_hz)
{
    const float px_oct = 22.4f;                  /* 10 octaves from 20 Hz across 224 px */
    float fc_oct = 0.6f + cut * 9.4f, q = 0.6f + res * res * 9.0f;
    int32_t base = y0 + h - 2, x, yp = 0, mid = y0 + h * 2 / 5;
    for (x = 0; x < 224; x += 45)
        cv_rect(8 + x, y0, 1, h, mix(K_BG, K_LINE, 8));
    cv_rect(8, mid, 224, 1, mix(K_BG, K_LINE, 8));
    for (x = 0; x < 224; x++) {
        float d = (float)x / px_oct - fc_oct, r2 = fm_exp2f(2.0f * d), a = 1.0f - r2;
        float m2 = 1.0f / (a * a + r2 / (q * q)), db;
        int32_t y;
        if (poles == 4)
            m2 *= 1.0f / (a * a + r2 * 2.0f);
        db = 3.0103f * fm_log2f(m2 > 1e-20f ? m2 : 1e-20f);
        y = mid - (int32_t)(db * 1.4f);
        y = y < y0 + 2 ? y0 + 2 : y > base ? base : y;
        col(8 + x, y, x ? yp : y, base, c, mix(K_BG, c, 4));
        yp = y;
    }
    if (live_hz > 20.0f) {
        int32_t lx = (int32_t)(fm_log2f(live_hz * (1.0f / 20.0f)) * px_oct);
        if (lx >= 0 && lx < 224)
            cv_rect(8 + lx, y0, 2, h, K_HOT);
    }
}

/* the delay: its taps, left and right in turn, falling by the feedback */
static void draw_taps(int32_t y0, int32_t h, uint16_t c)
{
    int dt = par_get(P_DLY_T), k;
    float fb = knorm(P_DLY_FB), a = 1.0f;
    int32_t mid = y0 + h / 2;
    cv_rect(8, mid, 224, 1, K_LINE);
    for (k = 0; k < 64; k++) {
        int32_t x = 8 + k * (dt < 1 ? 1 : dt) * 10, hh = (int32_t)(a * (float)(h / 2 - 4));
        if (x > 226 || hh < 1)
            break;
        if (!k)
            cv_rect(x, mid - hh, 6, 2 * hh, K_TEXT);
        else if (k & 1)
            cv_rect(x, mid - hh, 6, hh, c);
        else
            cv_rect(x, mid, 6, hh, c);
        a *= k ? fb : 0.8f;
    }
    cv_text(232 - text_w(&FONT_XS, "LEFT"), y0 + 2, &FONT_XS, "LEFT", K_DIM);
    cv_text(232 - text_w(&FONT_XS, "RIGHT"), y0 + h - 16, &FONT_XS, "RIGHT", K_DIM);
}

/* a track's tag: its short name on its colour */
static void tag(int32_t x, int32_t y, int t, int dim)
{
    cv_round(x, y, 24, 15, 4, dim ? K_LINE : TC(t));
    text_c(x + 12, y, &FONT_XS, AC_TRACK_SHORT[t], dim ? K_DIM : K_BG);
}

static void draw_header(void)
{
    int msg = plat_ms() < ui.msg_until;
    uint32_t h = hash(hash(2166136261u, (uint32_t)ac_rs.pat | (uint32_t)(ac_rs.queued + 1) << 5 | (uint32_t)ac_rs.chain_on << 10 |
                                            (uint32_t)ac_rs.chain_pos << 11 | (uint32_t)ac_rs.loop_on << 16 | (uint32_t)ui.fill << 17 |
                                            (uint32_t)blink() << 18),
                      ac_playing | (uint32_t)(ui.dirty != 0) << 1 | (uint32_t)msg << 2 | (uint32_t)ui.rec << 3 | (uint32_t)ac_ext << 4 |
                          (uint32_t)par_get(P_THEME) << 5 | (uint32_t)par_get(P_TEMPO) << 8);
    if (ac_ext)
        h = hash(h, (uint32_t)(ac_bpm + 0.5f));
    if (msg)
        h = hash(hash(h, (uint32_t)ui.msg[0][0] << 8 | ui.msg[0][1] | (uint32_t)ui.msg[1][0] << 16 | (uint32_t)ui.msg[1][5] << 24),
                 ui.msg_until);
    if (h == ui.sig[0])
        return;
    ui.sig[0] = h;
    cv_begin(240, HDR_H, K_BG);
    if (msg) {
        int32_t x = cv_text(8, 6, &FONT_B, ui.msg[0], K_TEXT);
        cv_text(x + 8, 6, &FONT_B, ui.msg[1], K_HOT);
    } else {
        int32_t x = 234, xl;
        char c[16];
        if (ui.dirty) {
            cv_round(x - 5, 12, 5, 5, 2, K_DIM);
            x -= 11;
        }
        if (ac_ext)
            itoa_u((uint32_t)(ac_bpm + 0.5f), scpy(c, "EXT "));
        else
            itoa_u((uint32_t)par_get(P_TEMPO), c);
        x -= text_w(&FONT_S, c);
        cv_text(x, 6, &FONT_S, c, ac_ext ? K_HOT : K_DIM);
        x -= 8;
        x -= 9;
        if (ac_playing) {                        /* a play triangle */
            int32_t j;
            for (j = 0; j < 5; j++)
                cv_rect(x + j, 9 + j, 1, 11 - 2 * j, K_ACC);
        } else {
            cv_rect(x, 10, 8, 8, K_DIM);
        }
        if (ui.rec) {
            x -= 30;
            cv_round(x, 7, 26, 15, 4, K_HOT);
            cv_text(x + 4, 6, &FONT_XS, "REC", K_BG);
        }
        itoa_u((uint32_t)ac_rs.pat + 1u, scpy(c, "P"));
        cv_round(4, 4, text_w(&FONT_B, c) + 12, 20, 6, K_ACC);
        xl = cv_text(10, 6, &FONT_B, c, K_BG) + 12;
        if (ac_rs.queued >= 0) {
            itoa_u((uint32_t)ac_rs.queued + 1u, scpy(c, "> P"));
            xl = cv_text(xl, 6, &FONT_B, c, blink() ? K_HOT : K_DIM) + 8;
        }
        if (ac_rs.chain_on && ac_set.seq.chain_n && xl < x - 40) {
            char *e = itoa_u((uint32_t)ac_rs.chain_pos + 1u, scpy(c, "C"));
            *e++ = '/';
            itoa_u(ac_set.seq.chain_n, e);
            xl = cv_text(xl, 7, &FONT_XS, c, K_DIM) + 6;
        }
        if (ac_rs.loop_on && xl < x - 36)
            xl = cv_text(xl, 7, &FONT_XS, "LOOP", K_HOT) + 6;
        if (ui.fill && xl < x - 30)
            cv_text(xl, 7, &FONT_XS, "FILL", K_HOT);
    }
    cv_blit(0, 0);
}

/* ------------------------------------------------------------- PATTERN --- */
/* eight rows of 18 px: the track's tag, then sixteen steps (1-16, or 17-32); the track picked on a panel, the
 * step playing marked on every row */
#define ROW_H 18
static void draw_cell(int32_t cx, int32_t cy, const rs_pat_t *p, int t, int s, int here, int muted)
{
    uint16_t c = TC(t);
    if (s >= p->len) {
        cv_rect(cx + 3, cy + 6, 5, 2, K_LINE);
        return;
    }
    if (!step_on(p, t, s)) {
        cv_round(cx, cy, 11, 14, 2, here ? K_DIM : mix(K_BG, K_LINE, 10));
        return;
    }
    if (muted)
        c = mix(c, K_BG, 10);
    if (here)
        c = mix(c, K_TEXT, 7);
    if (t == RS_BASS) {
        int g = p->bflag[s] & BF_GATE;
        uint16_t cc = p->bflag[s] & BF_ACC ? c : mix(c, K_BG, 5);
        if (g == GT_TIE && s)
            cv_rect(cx - 2, cy + 4, 2, 6, cc);
        cv_round(cx, cy + 1, 11, 12, 2, cc);
        if (p->bflag[s] & BF_SLIDE)
            cv_rect(cx + 6, cy + 13, 7, 2, cc);
        return;
    }
    if (is_drum(t) && rs_prob(p, t, s)) {        /* a chance: hollow */
        box(cx, cy, 11, 14, 2, c);
        cv_rect(cx + 3, cy + 14 - 3 * (4 - rs_prob(p, t, s)), 5, 3 * (4 - rs_prob(p, t, s)) - 2, c);
    } else {
        cv_round(cx, cy, 11, 14, 2, c);
    }
    if (is_drum(t) && rs_sub(p, t, s) > 1) {     /* sub-steps: notches */
        int n = rs_sub(p, t, s), j;
        for (j = 1; j < n; j++)
            cv_rect(cx + 1, cy + j * 14 / n, 9, 1, K_BG);
    }
}

static void draw_pat(void)
{
    const rs_pat_t *p = epat();
    int t, i, base = ui.page * 16;
    for (t = 0; t < NTRK; t++) {
        int32_t y = t * ROW_H;
        int muted = ui.mutes >> t & 1u;
        if (t == ui.track)
            cv_round(1, y, 238, ROW_H, 4, K_PANEL);
        tag(3, y + 1, t, muted);
        for (i = 0; i < 16; i++) {
            int s = base + i;
            draw_cell(31 + i * 13, y + 2, p, t, s, ac_playing && ac_rs.step == s, muted);
        }
        if (ac_glow[t] > 0.5f && !muted)
            cv_rect(28, y + 4, 2, 10, TC(t));
    }
}

/* ------------------------------------------------------------- STEP --- */
/* the track's steps on this page as big cells, two rows of eight: the drums' sub-steps and chance, the bass's
 * note, accent and slide, the accent's; the cursor boxed */
static void draw_step(void)
{
    const rs_pat_t *p = epat();
    int t = ui.track, i, base = ui.page * 16;
    uint16_t tc = TC(t);
    char s[24];
    int32_t x;
    tag(4, 2, t, 0);
    x = cv_text(34, 1, &FONT_B, AC_TRACK_NAME[t], K_TEXT) + 8;
    (void)x;
    {
        char *e = itoa_u((uint32_t)plen(), s);
        e = scpy(e, " x ");
        e = scpy(e, RS_TIME_NAME[p->time % RS_NTIME]);
        if (plen() > 16)
            scpy(e, base ? "  17-32" : "  1-16");
        cv_text(236 - text_w(&FONT_XS, s), 3, &FONT_XS, s, K_DIM);
    }
    for (i = 0; i < 16; i++) {
        int st = base + i, in = st < plen(), on = in && step_on(p, t, st);
        int32_t cx = 4 + (i % 8) * 29, cy = 26 + (i / 8) * 59, w = 27, h = 54;
        int acc = t == RS_BASS ? (p->bflag[st] & BF_ACC) != 0 : (int)(p->acc >> st & 1u);
        uint16_t bg = !in ? K_BG : !on ? K_PANEL : acc || t == RS_ACC ? tc : mix(tc, K_PANEL, 6);
        uint16_t fg = !in || !on ? K_DIM : K_BG;
        if (in)
            cv_round(cx, cy, w, h, 4, bg);
        else
            box(cx, cy, w, h, 1, K_LINE);
        if (ac_playing && ac_rs.step == st)
            cv_rect(cx + 3, cy + 2, w - 6, 3, K_TEXT);
        itoa_u((uint32_t)st + 1u, s);
        text_c(cx + w / 2, cy + 4, &FONT_XS, s, fg);
        if (on && t == RS_BASS) {
            if ((p->bflag[st] & BF_GATE) == GT_TIE)
                scpy(s, "TIE");
            else
                note_name(p->note[st], s);
            text_c(cx + w / 2, cy + 19, text_w(&FONT_S, s) <= w ? &FONT_S : &FONT_XS, s, fg);
            {
                char *e = s;
                if (acc)
                    *e++ = 'A';
                if (p->bflag[st] & BF_SLIDE)
                    *e++ = 'S';
                *e = 0;
                text_c(cx + w / 2, cy + 35, &FONT_XS, s, fg);
            }
        } else if (on && is_drum(t)) {
            itoa_u((uint32_t)rs_sub(p, t, st), scpy(s, "x"));
            text_c(cx + w / 2, cy + 19, &FONT_S, rs_sub(p, t, st) > 1 ? s : "X", fg);
            if (rs_prob(p, t, st))
                text_c(cx + w / 2, cy + 36, &FONT_XS, RS_PROB_NAME[rs_prob(p, t, st) & 3], fg);
            else if (acc)
                text_c(cx + w / 2, cy + 36, &FONT_XS, "A", fg);
        } else if (on) {
            text_c(cx + w / 2, cy + 19, &FONT_S, "A", fg);
        } else if (in) {
            text_c(cx + w / 2, cy + 19, &FONT_S, "-", K_LINE);
        }
        if (st == ui.step)
            box(cx - 1, cy - 1, w + 2, h + 2, 2, ui.rec ? K_HOT : K_TEXT);
    }
}

/* ------------------------------------------------------------- SOUND, FX --- */
static void draw_tabs(int t, int page, uint16_t c)
{
    int n = ac_banks(t), i;
    int32_t w = 236 / n;
    for (i = 0; i < n; i++) {
        int32_t x = 2 + i * w;
        char s[16];
        caps(s, ac_bank_name(t, i), sizeof s);
        if (i == page)
            cv_round(x + 1, 2, w - 2, 20, 5, c);
        text_c(x + w / 2, 4, &FONT_XS, s, i == page ? K_BG : K_DIM);
    }
}

static void draw_bars(int t, int page, int32_t y0, int32_t h, uint16_t c)
{
    int i;
    for (i = 0; i < 4; i++) {
        int k = ac_bank_param(t, page, i);
        int32_t x = 14 + i * 56, hf;
        char s[12];
        if (k < 0)
            continue;
        cv_round(x, y0, 40, h - 16, 4, K_PANEL);
        hf = (int32_t)(knorm(k) * (float)(h - 16));
        if (hf > 2)
            cv_round(x, y0 + h - 16 - hf, 40, hf, 4, c);
        caps(s, ac_param_info(k)->name, sizeof s);
        text_c(x + 20, y0 + h - 15, &FONT_XS, s, K_DIM);
    }
}

/* a drum's shape: its fall (Decay) and its pitch (Tune), its model's name */
static void draw_drum(int t, int32_t y0, int32_t h, uint16_t c)
{
    float dec = knorm(P_D(t, DK_DECAY)), lvl = knorm(P_D(t, DK_LEVEL)), tn = knorm(P_D(t, DK_TUNE));
    int32_t base = y0 + h - 4, top = y0 + 30, x, yp = top;
    char s[16];
    ac_param_text(P_D(t, DK_MODEL), par_get(P_D(t, DK_MODEL)), s);
    caps(s, s, sizeof s);
    text_c(120, y0, &FONT_M, s, K_TEXT);
    for (x = 0; x < 224; x++) {
        float k = fm_expf(-(float)x / (6.0f + dec * dec * 160.0f + (t == 3 ? 40.0f : 0.0f)));
        float w = fm_sin_turns((float)x * (0.02f + 0.06f * tn) * (t == 2 || t == 3 ? 4.0f : 1.0f));
        int32_t y = base - (int32_t)((float)(base - top) * lvl * k * (0.55f + 0.45f * w));
        col(8 + x, y, x ? yp : y, base, c, mix(K_BG, c, 4));
        yp = y;
    }
}

static void draw_sound(void)
{
    int t = ui.track, page = ui.bpage[t] % ac_banks(t);
    uint16_t c = TC(t);
    draw_tabs(t, page, c);
    if (t == RS_BASS && page == 0)
        draw_filter(30, 110, knorm(P_B_CUT), knorm(P_B_RES), 4, c, ac_playing ? ac_cutoff_hz() : 0.0f);
    else if (is_drum(t) && page == 0)
        draw_drum(t, 30, 112, c);
    else if (t == RS_ACC && page == 1)
        draw_taps(30, 110, K_COLD);
    else
        draw_bars(t, page, 32, 108, c);
}

static void draw_fxpage(void)
{
    int page = ui.fxpage % ac_banks(RS_ACC);
    draw_tabs(RS_ACC, page, K_ACC);
    if (page == 1)
        draw_taps(30, 110, K_COLD);
    else
        draw_bars(RS_ACC, page, 32, 108, K_COLD);
}

/* ------------------------------------------------------------- SONG --- */
static void draw_song(void)
{
    const rs_set_t *q = &ac_set.seq;
    int i;
    char s[16];
    int32_t x = cv_text(4, 2, &FONT_B, "CHAIN", K_TEXT) + 8;
    cv_text(x, 3, &FONT_XS, !q->chain_n ? "EMPTY" : ac_rs.chain_on ? "ON" : "OFF", ac_rs.chain_on ? K_ACC : K_DIM);
    cv_text(236 - text_w(&FONT_XS, "EDIT ADDS P"), 3, &FONT_XS, "EDIT ADDS P", K_DIM);
    for (i = 0; i < RS_NCHAIN; i++) {
        int32_t cx = 4 + (i % 4) * 59, cy = 26 + (i / 4) * 29, w = 55, h = 25;
        if (i < q->chain_n) {
            int now = ac_rs.chain_on && ac_rs.chain_pos == i;
            itoa_u((uint32_t)q->chain[i] + 1u, scpy(s, "P"));
            cv_round(cx, cy, w, h, 4, now ? K_ACC : K_PANEL);
            text_c(cx + w / 2, cy + 4, &FONT_S, s, now ? K_BG : K_TEXT);
        } else if (i == q->chain_n) {
            box(cx, cy, w, h, 1, K_LINE);
            text_c(cx + w / 2, cy + 4, &FONT_S, "+", K_DIM);
        } else {
            cv_rect(cx + w / 2 - 4, cy + h / 2, 8, 1, K_LINE);
        }
        if (i == ui.ent)
            box(cx - 2, cy - 2, w + 4, h + 4, 2, K_TEXT);
    }
}

/* ------------------------------------------------------------- SETUP --- */
static void draw_setup(void)
{
    int i;
    for (i = 0; i < AC_NSET; i++) {
        int32_t y = 2 + i * 21;
        int open = i == proj.set;
        char t[16];
        if (open)
            cv_round(2, y, 236, 20, 5, K_PANEL);
        t[0] = (char)('1' + i), t[1] = 0;
        cv_round(6, y + 2, 16, 16, 4, open ? K_ACC : K_LINE);
        text_c(14, y + 2, &FONT_XS, t, open ? K_BG : K_DIM);
        caps(t, open ? ac_set.name : set_name(i), sizeof t);
        cv_text(30, y + 2, &FONT_S, t, open ? K_TEXT : K_DIM);
        {
            const char *s = set_saved(i) ? "SAVED" : "AS IT CAME";
            cv_text(234 - text_w(&FONT_XS, s), y + 3, &FONT_XS, s, K_DIM);
        }
    }
    for (i = 0; i < AC_NTHEMES; i++) {
        int32_t x = 8 + i * 46;
        cv_round(x - 1, 111, 42, 24, 5, K_LINE);
        cv_round(x, 112, 40, 22, 5, THEMES[i].sw);
        if (i == theme_i())
            box(x - 3, 109, 46, 28, 2, K_TEXT);
    }
}

/* a button's card (help_tick): its name, then what it does */
#define HELP_LINES 4
static const char *const BTN_LABEL[NB] = {"FX", "SEL", "ENV", "LFO", "EDIT", "GLO", "HOME", "SAVE", "ARP", "SEQ",
                                          "PLAY", "REC", "OCT-", "OCT+"};
static int help_lines(int b, const char *l[HELP_LINES])
{
    int n = 0;
#define L(t) (l[n++] = (t))
    switch (b) {
    case B_HOME: L("PATTERN: EVERY TRACK"); L("WHITE KEYS THE STEPS,"); L("BLACK KEYS THE TRACK"); L("SEL + HOME: SQUELCH GAME"); break;
    case B_SEQ: L("STEP: SELECT THE STEP,"); L("KNOBS: SUB-STEPS, CHANCE,"); L("ACCENT, LENGTH (BASS: NOTE..)"); L("SEL: TIME, SHUFFLE, PATTERN"); break;
    case B_ENV: L("THE TRACK'S SOUND"); L("AGAIN: ITS NEXT BANK"); L("(SEL + KNOBS ON PATTERN:"); L("ITS SECOND FOUR)"); break;
    case B_LFO: L("FX: ACCENT, SIDECHAIN,"); L("DRIVE, FILTER; DELAY,"); L("REVERB; TEMPO, KEY"); L("AGAIN: THE NEXT PAGE"); break;
    case B_ARP: L("SONG: THE CHAIN"); L("EDIT ADDS THE PATTERN"); L("PLAYING, SEL + EDIT TAKES"); L("THE LAST OFF. FX: ON / OFF"); break;
    case B_GLO: L("SETUP: SET, THEME, LIGHTS,"); L("MIDI OUT. AGAIN: CHANNEL,"); L("TUNE, SYNC, DUO"); L("SEL + GLO: REMOTE"); break;
    case B_REC: L("PLAYING: A WHITE KEY"); L("RECORDS THE TRACK"); L("(THE BASS: EVERY KEY A NOTE)"); L("SEL + REC: ROLL A BASS LINE"); break;
    case B_OCTDN: L("THE TRACK A STEP EARLIER"); L("SEL: THE KEYS' OCTAVE"); L(""); L("WITH OCT+, 5 S: UPDATE MODE"); break;
    case B_OCTUP: L("THE TRACK A STEP LATER"); L("SEL: THE KEYS' OCTAVE"); L(""); L("WITH OCT-, 5 S: UPDATE MODE"); break;
    case B_SAVE: L("SAVES THE SET"); L("AND THE DEVICE"); L("HOLD ON SETUP:"); L("THE SET AS IT CAME"); break;
    default: break;
    }
#undef L
    return n;
}

static void draw_help(void)
{
    const char *l[HELP_LINES];
    int n = help_lines(ui.help - 1, l), k;
    cv_round(12, 10, 216, 124, 6, K_PANEL);
    cv_round(12, 10, 216, 26, 6, K_ACC);
    cv_rect(12, 30, 216, 6, K_ACC);
    text_c(120, 14, &FONT_B, BTN_LABEL[ui.help - 1], K_BG);
    for (k = 0; k < n; k++)
        text_c(120, 48 + k * 20, &FONT_S, l[k], K_TEXT);
}

/* FX held: the eight tracks, mute (black keys) and solo (white keys 1-8) */
static void draw_fxwin(void)
{
    int t;
    cv_text(8, 0, &FONT_B, "MUTES", K_TEXT);
    cv_text(76, 2, &FONT_XS, "BLACK: MUTE  WHITE: SOLO", K_DIM);
    for (t = 0; t < NTRK; t++) {
        int32_t x = 4 + (t % 4) * 59, y = 24 + (t / 4) * 60;
        int muted = ui.mutes >> t & 1u;
        cv_round(x, y, 55, 56, 6, muted ? K_PANEL : TC(t));
        text_c(x + 27, y + 8, &FONT_B, AC_TRACK_SHORT[t], muted ? K_DIM : K_BG);
        text_c(x + 27, y + 32, &FONT_XS, muted ? "MUTE" : "ON", muted ? K_HOT : K_BG);
    }
}

static void draw_main(void)
{
    uint32_t h, k;
    if (ui.frame % 3u)                           /* 20 frames a second */
        return;
    if (ui.fxwin) {
        h = hash(0x4D555445u, ui.mutes | (uint32_t)par_get(P_THEME) << 8);
        if (h != ui.sig[1]) {
            ui.sig[1] = h;
            cv_begin(240, MAIN_H, K_BG);
            draw_fxwin();
            cv_blit(0, MAIN_Y);
        }
        return;
    }
    if (ui.help) {
        h = hash(0x48454C50u, ui.help | (uint32_t)par_get(P_THEME) << 8);
        if (h != ui.sig[1]) {
            ui.sig[1] = h;
            cv_begin(240, MAIN_H, K_BG);
            draw_help();
            cv_blit(0, MAIN_Y);
        }
        return;
    }
    h = hash(2166136261u, ui.view | (uint32_t)ui.track << 4 | (uint32_t)ui.step << 8 | (uint32_t)ui.ent << 13 |
                              (uint32_t)ui.page << 18 | (uint32_t)ui.shift << 22 | (uint32_t)ui.rec << 23 |
                              (uint32_t)ac_playing << 27 | (uint32_t)blink() << 28);
    h = hash(h, ui.mutes | (uint32_t)ui.bpage[ui.track] << 8 | (uint32_t)ui.fxpage << 12 | (uint32_t)ui.setpage << 16 |
                    (uint32_t)proj.set << 20 | ui.saves << 24);
    h = hash(h, (uint32_t)ac_rs.pat | (uint32_t)(ac_rs.queued + 1) << 5 | (uint32_t)(ac_rs.step + 1) << 10 |
                    (uint32_t)ac_rs.chain_on << 16 | (uint32_t)ac_rs.chain_pos << 17);
    for (k = 0; k < NTRK; k++)
        h = hash(h, ac_glow[k] > 0.5f);
    {
        const uint32_t *w = (const uint32_t *)(const void *)&ac_set;
        for (k = 0; k < sizeof ac_set / 4u; k++)
            h = hash(h, w[k]);
        for (k = 0; k < (uint32_t)NDEV; k++)
            h = hash(h, (uint32_t)proj.dev[k]);
    }
    if (ui.view == V_SOUND && ui.track == RS_BASS && ac_playing)
        h = hash(h, (uint32_t)(ac_cutoff_hz() * 0.05f));
    if (h == ui.sig[1])
        return;
    ui.sig[1] = h;
    cv_begin(240, MAIN_H, K_BG);
    switch (ui.view) {
    case V_STEP: draw_step(); break;
    case V_SOUND: draw_sound(); break;
    case V_FX: draw_fxpage(); break;
    case V_SONG: draw_song(); break;
    case V_SETUP: draw_setup(); break;
    default: draw_pat(); break;
    }
    cv_blit(0, MAIN_Y);
}

/* the knob strip: a rule with the page's name (and the track's), a cell a knob */
static void draw_knobs(void)
{
    uint32_t h = hash(2166136261u, ui.view | (uint32_t)ui.touched << 8 | (uint32_t)ui.track << 12 | (uint32_t)par_get(P_THEME) << 20 |
                                       (uint32_t)ui.shift << 28), i;
    int now_touch = plat_ms() < ui.touch_until, tracked = ui.view != V_FX && ui.view != V_SETUP && ui.view != V_SONG;
    for (i = 0; i < 4; i++) {
        int k = view_knob((int)i);
        h = hash(h, (uint32_t)knob_get(k) | (uint32_t)k << 16);
    }
    h = hash(h, (uint32_t)now_touch | (uint32_t)ui.bpage[ui.track] << 1 | (uint32_t)ui.fxpage << 4 | (uint32_t)ui.setpage << 7 |
                    (uint32_t)ui.step << 9 | (uint32_t)ui.ent << 14 | (uint32_t)epat()->bflag[ui.step % RS_NSTEP] << 19 |
                    (uint32_t)ac_set.seq.chain_n << 24 | (uint32_t)step_on(epat(), ui.track, ui.step % RS_NSTEP) << 29);
    if (h == ui.sig[2])
        return;
    ui.sig[2] = h;
    cv_begin(240, KNB_H, K_BG);
    {
        char t[40], u[16], *e;
        int32_t xt;
        caps(t, VIEW_NAME[ui.view], 16);
        for (e = t; *e; e++)
            ;
        if (tracked) {
            e = scpy(e, " - ");
            caps(u, AC_TRACK_NAME[ui.track], sizeof u);
            e = scpy(e, u);
        }
        if (ui.view == V_SOUND || ui.view == V_FX || ui.view == V_PAT) {
            int tt = ui.view == V_FX ? RS_ACC : ui.track;
            int bk = ui.view == V_FX ? ui.fxpage : ui.view == V_PAT ? ui.shift : ui.bpage[tt];
            if (ui.view != V_PAT || ui.shift) {
                e = scpy(e, " ");
                caps(u, ac_bank_name(tt, bk % ac_banks(tt)), sizeof u);
                scpy(e, u);
            }
        } else if (ui.view == V_STEP) {
            e = scpy(e, " ");
            itoa_u((uint32_t)ui.step + 1u, e);
        } else if (ui.view == V_SETUP) {
            scpy(e, ui.setpage ? " - DEVICE" : "");
        }
        xt = 236 - text_w(&FONT_XS, t);
        cv_rect(4, 5, xt - 10, 1, K_LINE);
        cv_text(xt, -1, &FONT_XS, t, tracked ? TC(ui.track) : K_ACC);
    }
    for (i = 0; i < 4; i++) {
        int k = view_knob((int)i), lo, hi, v, hot = now_touch && ui.touched == (int)i;
        int32_t x = (int32_t)i * 60, cx = x + 30;
        char t[24];
        uint16_t bg = hot ? K_PANEL : K_BG, fill = hot ? K_ACC : K_COLD;
        if (k == K_NONE)
            continue;
        if (i)
            cv_rect(x, 18, 1, 44, K_LINE);
        if (hot)
            cv_round(x + 3, 12, 54, 56, 6, K_PANEL);
        knob_range(k, &lo, &hi);
        v = knob_get(k);
        caps(t, knob_label(k), sizeof t);
        {
            const felucca_font_t *f = text_w(&FONT_S, t) <= 57 ? &FONT_S : &FONT_XS;
            text_c(cx, f == &FONT_S ? 12 : 13, f, t, hot ? K_TEXT : K_DIM);
        }
        if (k == K_NOTE) {                       /* the step's note, big */
            knob_text(k, t);
            caps(t, t, sizeof t);
            text_c(cx, 32, &FONT_M, t, hot ? K_ACC : K_TEXT);
            continue;
        }
        if (k == P_THEME) {                      /* the themes' swatches */
            int j;
            for (j = 0; j < AC_NTHEMES; j++) {
                cv_round(cx - 25 + j * 10, 34, 10, j == v ? 14 : 10, 2, K_LINE);
                cv_round(cx - 24 + j * 10, 35, 8, j == v ? 12 : 8, 2, THEMES[j].sw);
            }
        } else if (hi - lo < 6) {
            int nn = hi - lo + 1, j, pw = nn > 4 ? 6 : 9, gap = 3, w0 = nn * (pw + gap) - gap;
            for (j = 0; j < nn; j++)
                cv_round(cx - w0 / 2 + j * (pw + gap), 37, pw, 8, 2, j == v - lo ? fill : K_LINE);
        } else {
            arc(cx, 40, 12, hi > lo ? (float)(v - lo) / (float)(hi - lo) : 0.0f, K_LINE, fill, bg, lo < 0);
        }
        knob_text(k, t);
        {
            const felucca_font_t *f = text_w(&FONT_B, t) <= 57 ? &FONT_B : text_w(&FONT_S, t) <= 57 ? &FONT_S : &FONT_XS;
            text_c(cx, f == &FONT_XS ? 53 : 52, f, t, hot ? K_ACC : K_TEXT);
        }
    }
    cv_blit(0, KNB_Y);
}

/* the lights: the page's button, PLAY, REC, FX while the chain plays. The white keys: the track's steps on this
 * page (the step playing flickers); the black keys: the track picked. SEL held: white keys the patterns with
 * something in them (the one playing blinking). FX held: black keys the tracks not muted */
static void leds(void)
{
    uint32_t b = 0, k = 0, i;
    const rs_pat_t *p = epat();
    if (ui.fxwin) {
        for (i = 0; i < NTRK; i++)
            if (!(ui.mutes >> i & 1u))
                k |= 1u << BLACK_KEY[i];
        plat_glow(1);
        plat_leds(1u << B_FX, k);
        return;
    }
    b |= 1u << VIEW_BTN[ui.view];
    if (ac_playing)
        b |= 1u << B_PLAY;
    if (ui.rec)
        b |= 1u << B_REC;
    if (ac_rs.chain_on)
        b |= 1u << B_FX;
    if (ui.btn >> B_SEL & 1u) {
        b |= 1u << B_SEL;
        for (i = 0; i < RS_NPAT; i++) {
            int on = !pat_empty(&ac_set.seq.pat[i]);
            if ((int)i == ac_rs.pat || (int)i == ac_rs.queued)
                on = blink();
            if (on)
                k |= 1u << WHITE_KEY[i];
        }
    } else if (par_get(P_LEDS)) {
        int base = ui.page * 16;
        for (i = 0; i < 16; i++) {
            int s = base + (int)i, on = s < plen() && step_on(p, ui.track, s);
            if (ac_playing && ac_rs.step == s)
                on = !on;
            if (on)
                k |= 1u << WHITE_KEY[i];
        }
        k |= 1u << BLACK_KEY[ui.track];
        if (ui.fill)
            k |= 1u << BLACK_KEY[9];
    }
    plat_play_red(ac_playing && ui.rec);
    plat_glow(par_get(P_LEDS) == 1);
    plat_leds(b, k);
}

/* THE BOOT CARDS (as HYP-1's, GRAV-1's and BIT-1's). First RedtailWorks: a pixel red panda on the name; then
 * RTM-8 in big pixel letters, hot orange over a dark shadow, the sixteen steps lighting. Any button or key: straight in. They keep their own colours under every theme. */
#define PANDA_W 32
#define PANDA_H 25
static const char *const PANDA[PANDA_H] = {
    ".WWW..............WWW...........",
    ".WBBW............WBBW...........",
    ".WBBRRRRRRRRRRRRRRBBW...........",
    "..RRRRRRRRRRRRRRRRRR............",
    ".RRRWWWRRRRRRRRWWWRRR...........",
    ".RRRRRRRRRRRRRRRRRRRR...........",
    ".RRRRKKRRRRRRRRKKRRRR...........",
    ".RWWDKKDRRRRRRDKKDWWR...........",
    ".WWWWDDWWWWWWWWDDWWWW...........",
    ".WWWWWDDWWKKWWDDWWWWW...........",
    "..WWWWWDDWWWWDDWWWWW........DDD.",
    "...DWWWWDDWWDDWWWWD........DDDDD",
    "....DDWWWWWWWWWWDD.........TTTTT",
    "......DDDDDDDDDD...........TTTTT",
    "......DRRRRRRRRD...........RRRRR",
    ".....BRRRRRRRRRRB..........RRRRR",
    "....BBRRRRRRRRRRBB.........TTTTT",
    "....BBBRRRRRRRRBBB........TTTTTT",
    "...BBBBBRRRRRRBBBBB.......RRRRRR",
    "...BBBBBBBBBBBBBBBB......RRRRRR.",
    "...BBBBBBBBBBBBBBBBRRTTRRTTTTT..",
    "...BBBBBBBBBBBBBBBBRRTTRRTTTTT..",
    "....BBBB.BBBB.BBBBRRRTTRRRRRR...",
    "...KKBBB..BB..BBBKKDDTTDDDD.....",
    "...KKKK...KK...KKKK............."
};
static uint16_t panda_col(char c)
{
    switch (c) {
    case 'R': return RGB(200, 84, 32);
    case 'D': return RGB(140, 52, 20);
    case 'T': return RGB(232, 156, 92);
    case 'W': return RGB(246, 236, 222);
    case 'B': return RGB(64, 30, 22);
    case 'K': return RGB(24, 16, 18);
    default: return 0;
    }
}
#define K_RUST RGB(200, 84, 32)
#define K_RINGS RGB(232, 156, 92)
#define SPL_BG RGB(8, 8, 6)
#define SPL_LINE RGB(60, 56, 44)
#define SPL_DIM RGB(150, 146, 120)
#define SPL_ACID RGB(250, 222, 30)

static void draw_splash(void)
{
    int i, x, y;
    lcd_fill(0, 0, 240, 240, SPL_BG);
    cv_begin(240, 96, SPL_BG);
    for (y = 0; y < PANDA_H; y++)
        for (x = 0; PANDA[y][x]; x++)
            if (PANDA[y][x] != '.')
                cv_rect(120 - PANDA_W * 3 / 2 + x * 3, 96 - PANDA_H * 3 - 4 + y * 3, 3, 3, panda_col(PANDA[y][x]));
    cv_blit(0, 0);
    cv_begin(240, 144, SPL_BG);
    text_c(120, 0, &FONT_L, "REDTAIL", K_RUST);
    text_c(120, 36, &FONT_L, "WORKS", K_RINGS);
    for (i = 0; i < 9; i++)
        cv_rect(48 + i * 16, 86, 12, 6, i & 1 ? K_RINGS : K_RUST);
    cv_rect(40, 80, 160, 1, SPL_LINE);
    cv_rect(40, 97, 160, 1, SPL_LINE);
    cv_rect(40, 80, 1, 18, SPL_LINE);
    cv_rect(199, 80, 1, 18, SPL_LINE);
    text_c(120, 110, &FONT_XS, "PRESENTS", SPL_DIM);
    cv_blit(0, 96);
}

/* the RTM-8 card: big 5 x 7 pixel letters (6 px a pixel) */
#define BIG_N 5
static const uint8_t BIG_GLYPH[BIG_N][7] = {
    {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11},  /* R */
    {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04},  /* T */
    {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11},  /* M */
    {0x00, 0x00, 0x00, 0x0E, 0x00, 0x00, 0x00},  /* - */
    {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E},  /* 8 */
};
#define SPLASH_STEP_Y 184
#define SPL_HOT RGB(255, 96, 40)
static void draw_card(void)
{
    int g, r, c, pass;
    lcd_fill(0, 0, 240, 240, SPL_BG);
    cv_begin(240, 144, SPL_BG);
    for (pass = 0; pass < 2; pass++)
        for (g = 0; g < BIG_N; g++)
            for (r = 0; r < 7; r++)
                for (c = 0; c < 5; c++)
                    if (BIG_GLYPH[g][r] >> (4 - c) & 1u) {
                        int32_t gx = 33 + (g * 6 + c) * 6 + (pass ? 0 : 3), gy = 10 + r * 6 + (pass ? 0 : 3);
                        cv_rect(gx, gy, 6, 6, pass ? (r < 2 ? RGB(255, 190, 140) : SPL_HOT) : RGB(90, 30, 6));
                    }
    text_c(120, 70, &FONT_S, "A DRUM AND", RGB(240, 236, 220));
    text_c(120, 88, &FONT_S, "BASS BOX", RGB(240, 236, 220));
    text_c(120, 112, &FONT_XS, EN_VERSION[0] == 'D' ? "EXPERIMENTAL" : "EXPERIMENTAL  //  " EN_VERSION, SPL_HOT);
    cv_blit(0, 24);
    for (c = 0; c < 16; c++)
        lcd_fill(8 + c * 14, SPLASH_STEP_Y, 11, 11, SPL_LINE);
}

static void splash_tick(void)
{
    static const uint16_t STEP_C[4] = {RGB(255, 96, 40), RGB(250, 222, 30), RGB(60, 200, 255), RGB(200, 110, 255)};
    uint32_t t = plat_ms() - ui.boot_t, t1 = ui_splash_ms * 17u / 32u, n, k = 0, i;
    if (ui.splash == 1) {
        if (t < t1)
            return;
        ui.splash = 2;
        draw_card();
    }
    n = (t - t1) * 17u / (ui_splash_ms - t1 + 1u);
    if (n > 16u)
        n = 16u;
    for (; ui.splash_step < n; ui.splash_step++)
        lcd_fill(8 + ui.splash_step * 14, SPLASH_STEP_Y, 11, 11, STEP_C[ui.splash_step % 4u]);
    for (i = 0; i < n; i++)
        k |= 1u << WHITE_KEY[i];
    plat_glow(1);
    plat_leds(n ? 1u << B_PLAY : 0u, k);
}

/* SQUELCH (game.c): what falls is the playing pattern's drums, four lanes: the kick, the snare, the hats (closed
 * and open), the clap and the perc. A step whose chance is under 100%, or a muted track, gives no note. */
static int gm_step(void) { return ac_playing ? ac_rs.step : -1; }
static int gm_len(void) { int l = ac_set.seq.pat[ac_rs.pat].len; return l < 1 ? 16 : l; }
static int gm_per_beat(void)
{
    static const uint8_t PB[RS_NTIME] = {4, 6, 2, 8};
    return PB[ac_set.seq.pat[ac_rs.pat].time % RS_NTIME];
}
static int gm_note(int lane, int i)
{
    static const int8_t LANE_T[4][2] = {{0, -1}, {1, -1}, {2, 3}, {4, 5}};
    const rs_pat_t *p = &ac_set.seq.pat[ac_rs.pat];
    int k;
    for (k = 0; k < 2; k++) {
        int t = LANE_T[lane][k];
        if (t >= 0 && !ui.mutes && (p->on[t] >> i & 1u) && !rs_prob(p, t, i))
            return 1;
        if (t >= 0 && ui.mutes && !(ui.mutes >> t & 1u) && (p->on[t] >> i & 1u) && !rs_prob(p, t, i))
            return 1;
    }
    return 0;
}
static uint16_t gm_col(int lane) { static const uint8_t T[4] = {0, 1, 2, 4}; return TC(T[lane]); }
static const char *gm_lane_name(int lane) { static const char *const N[4] = {"KICK", "SNARE", "HATS", "CLAP"}; return N[lane]; }
static const char *gm_what(void) { return "THE DRUMS AS THEY PLAY"; }
#include "game.c"

/* DUO (acd.h): as the lead, about once a second who leads and the key, and each pattern picked or fill held as it
 * happens; as the follow, the same picked here */
static struct { uint32_t hello_t, heard, sections, fills, seen_t; int queued, fill, peer_said; } duo;
static void duo_tick(void)
{
    int mode = par_get(P_DUO);
    uint32_t now = plat_ms();
    if (mode == AC_DUO_LEAD) {
        if (now - duo.hello_t >= 1000u) {
            duo.hello_t = now;
            ac_duo(AC_CC_HELLO, AC_DUO_ME);
            ac_duo(AC_CC_ROOT, par_get(P_ROOT));
        }
        if (ac_rs.queued != duo.queued) {
            duo.queued = ac_rs.queued;
            if (ac_rs.queued >= 0)
                ac_duo(AC_CC_SECTION, ac_rs.queued | (ac_rs.qnow ? 64 : 0));
        }
        if (ui.fill != duo.fill) {
            duo.fill = ui.fill;
            ac_duo(AC_CC_FILL, ui.fill ? 127 : 0);
        }
        return;
    }
    if (mode != AC_DUO_FOLLOW) {                 /* not following: what came in is old news by the time it is */
        duo.heard = ac_duo_heard, duo.sections = ac_duo_sections, duo.fills = ac_duo_fills;
        duo.peer_said = 0;
        return;
    }
    if (ac_duo_heard != duo.heard) {
        duo.heard = ac_duo_heard;
        duo.seen_t = now;
        if (!duo.peer_said) {
            duo.peer_said = 1;
            say("DUO", ac_duo_peer == 1 ? "FOLLOWING ACD-1" : ac_duo_peer == 2 ? "FOLLOWING RTM-8" : "FOLLOWING");
        }
        if (par_get(P_ROOT) != ac_duo_root)
            par_put(P_ROOT, ac_duo_root);       /* its key: SEL + REC rolls in it */
    }
    if (duo.peer_said && now - duo.seen_t > 3000u)
        duo.peer_said = 0;
    if (ac_duo_sections != duo.sections) {
        duo.sections = ac_duo_sections;
        ac_pick(ac_duo_section & 15, (ac_duo_section & 64) != 0);
    }
    if (ac_duo_fills != duo.fills) {
        duo.fills = ac_duo_fills;
        ac_fill(ac_duo_fill);
    }
}

void ui_init(void)
{
    memset(&ui, 0, sizeof ui);
    ui.touched = -1;
    ui.loop_a = -1;
    duo.queued = -1;
    ui.boot_t = plat_ms();
    ui.seed = 0x8E7A0001u;
    ui.splash = ui_splash_ms > 0u;
    if (ui.splash) {
        draw_splash();
    } else {
        lcd_fill(0, 0, 240, 240, K_BG);
        if (!ac_playing)                         /* it plays from the moment it's on, as every RedtailWorks firmware */
            ac_play();
    }
}

void ui_frame(void)
{
    if (rm.on) {
        rm_tick();
        if (rm.on) {
            plat_glow(1);
            plat_leds(rm.lit_b, rm.lit_k);
            return;
        }
    }
    if (ui.splash) {
        uint32_t held = plat_buttons() | plat_keys();
        if (plat_ms() - ui.boot_t < ui_splash_ms && !held) {
            splash_tick();
            return;
        }
        ui.splash = 0;
        ui.btn = plat_buttons();
        ui.keys = plat_keys();
        ui.btn_used = ui.btn;
        lcd_fill(0, 0, 240, 240, K_BG);
        if (!ac_playing)
            ac_play();
    }
    duo_tick();
    if (gm.on) {
        gm_frame();
        return;
    }
    input();
    if (gm.on)
        return;
    draw_header();
    draw_main();
    draw_knobs();
    leds();
    ui.frame++;
}

void ui_input_only(void)
{
    if (!ui.splash && !gm.on)
        input();
}

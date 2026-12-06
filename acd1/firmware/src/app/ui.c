/* SPDX-License-Identifier: GPL-3.0-only */
/* ACD-1 UI: the panel and the screen of a live acid box. Part of the unity build (after gfx.c and project.c);
 * the host simulator includes it too. The panel's handling (knobs, help cards, the boot cards) is BIT-1's.
 *
 *   ALGORITHM      the voice: bass, lead, pad (the cursor's voice, which the keys and knobs work on)
 *   PRESETS        its bank, 1-10: queued to the end of the bank playing      (SEL + PRESETS: on the next step)
 *   SEL + KEY      white keys 1-10: the voice's bank, queued
 *   keys           play the voice (its sequence off, or Keys at Play), or transpose its sequence (Keys at
 *                  Transpose). With REC on the Bank page: each key writes the step at the cursor, which moves on
 *   OCT- / OCT+    the voice's sequence an octave (landing on its next step) while it plays; else the keys'
 *                  octave. SEL + OCT: on Bank, the step a semitone; elsewhere the keys' octave
 *   FX             the voice's sequence off (the keys play it) / on; held: black keys 1-3 mute, white 1-3 solo
 *   PLAY           play / stop                                                (SEL + PLAY: from the top)
 *   REC            the keys write steps (and to the Bank page)                (SEL + REC: roll a new line)
 *   EDIT           Bank: a copy into the next empty bank (SEL: clear it). Chain: the bank playing onto the
 *                  chain's end (SEL: the last entry off). Live: the voice's chain on / off
 *   SELECT         Bank: the step. Chain: the entry. Voice, Space, Setup: the page. Live: the tempo
 *   HOME LIVE      SEQ BANK    ENV VOICE (again: its next page)    LFO SPACE (again: the next)
 *   ARP CHAIN      GLO SETUP (again: the device)    SEL + GLO: REMOTE, the panel plays the browser's emulator
 *   KNOB 1-4       the page's four (Bank: the step's note, gate, accent and slide (the pad: its chord),
 *                  octave; with SEL: the bank's length, time, the bank shown, swing. Chain: the entry's bank,
 *                  repeats, the chain on, the link; with SEL: the link's map)
 *   SAVE           saves the set (and the device); held 1.5 s on SETUP: the set as it came */
#include "../dsp/fastmath.h"

enum { V_LIVE, V_BANK, V_VOICE, V_SPACE, V_CHAIN, V_SETUP, NVIEWS };
static const char *const VIEW_NAME[NVIEWS] = {"Live", "Bank", "Voice", "Space", "Chain", "Setup"};
static const uint8_t VIEW_BTN[NVIEWS] = {B_HOME, B_SEQ, B_ENV, B_LFO, B_ARP, B_GLO};
enum { K_NOTE = 200, K_GATE, K_FLAG, K_CHORD, K_SOCT, K_LEN, K_TIME, K_EBANK, K_CBANK, K_CREPS, K_CHON, K_LINK,
       K_MSCENE, K_MAP, K_SET, K_NONE };
static const char *const K_LABEL[K_NONE - K_NOTE] = {"Note", "Gate", "Acc/Slide", "Chord", "Octave", "Length",
                                                     "Time", "Bank", "Bank", "Repeats", "Chain", "Link", "Scene",
                                                     "Goes to", "Set"};
#define SETUP_PAGES 2

static struct {
    uint8_t view, voice, rec, fxwin, mutes;
    uint8_t shift;                     /* SEL held on Bank or Chain: the second set of knobs */
    uint8_t vpage[SQ_NVOICE], spage, setpage;
    uint8_t step;                      /* Bank: the step at the cursor */
    uint8_t ebank[SQ_NVOICE];          /* Bank: the bank shown, each voice */
    uint8_t ent, mscene;               /* Chain: the entry at the cursor; the map's scene */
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
    uint8_t key_voice[NKEYS];          /* each held key: the voice it plays + 1 (0: none), and its note */
    uint8_t key_note[NKEYS];
    uint8_t midi_held[128];            /* MIDI in notes held: the voice they went to + 1 */
    uint32_t discard_until;            /* a set changed with changes unsaved: a second turn before this drops them */
    uint32_t seed;
} ui;
uint32_t ui_splash_ms = 3200u;          /* the boot cards: RedtailWorks, then ACD-1 (the host's tests set 0) */

/* ------------------------------------------------------------- themes --- */
/* Yellow (black on acid yellow), Green (phosphor on black), Purple, Blue, Red. Each has its own three voice
 * colours, and a swatch (its colour, for the Setup page). */
typedef struct {
    uint16_t bg, panel, line, dim, text, acc, hot, cold, sw;
    uint16_t vc[SQ_NVOICE];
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
#define VC(v) (th()->vc[(v) % SQ_NVOICE])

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
static void bank_text(const char *pre, int b, char *t) { itoa_u((uint32_t)b + 1u, scpy(t, pre)); }

static void mark_dirty(void) { ui.dirty |= 1u; }
int ui_dirty(void) { return ui.dirty != 0; }

/* ------------------------------------------------------ the sequences --- */
static const sq_voice_t *sv(int v) { return &ac_sq.v[v % SQ_NVOICE]; }
static sq_bank_t *ebank(void) { return &ac_set.seq.bank[ui.voice][ui.ebank[ui.voice] % SQ_NBANK]; }
static sq_step_t *cur_step(void) { return &ebank()->step[ui.step % SQ_NSTEP]; }
static sq_chain_t *cur_chain(void) { return &ac_set.seq.chain[ui.voice]; }
static int seq_is_on(int v) { return sv(v)->seq_on || sv(v)->seq_on_to; }
static int live_page(int v) { return v == SQ_BASS ? 0 : 1; }   /* the Live page's knobs: the voice's filter */
static int bank_empty(const sq_bank_t *b)
{
    int i;
    for (i = 0; i < SQ_NSTEP; i++)
        if (b->step[i].gate != GT_REST)
            return 0;
    return 1;
}
static void banks_to_playing(void)
{
    int v;
    for (v = 0; v < SQ_NVOICE; v++)
        ui.ebank[v] = (uint8_t)(sv(v)->bank % SQ_NBANK);
}

/* ------------------------------------------------------------ the knobs --- */
static int view_knob(int i)
{
    static const int BANK_K[2][4] = {{K_NOTE, K_GATE, K_FLAG, K_SOCT}, {K_LEN, K_TIME, K_EBANK, P_SWING}};
    static const int CHAIN_K[2][4] = {{K_CBANK, K_CREPS, K_CHON, K_LINK}, {K_MSCENE, K_MAP, K_NONE, K_NONE}};
    static const int SETUP_K[SETUP_PAGES][4] = {{K_SET, P_THEME, P_LEDS, P_MIDI}, {P_MCH, P_TUNE, P_SYNC, P_DUO}};
    int v = ui.voice, p = -1;
    i &= 3;
    switch (ui.view) {
    case V_LIVE: p = ac_page_param(v, live_page(v), i); break;
    case V_BANK:
        p = BANK_K[ui.shift & 1][i];
        if (p == K_FLAG && v == SQ_PAD)
            p = K_CHORD;
        return p;
    case V_VOICE: p = ac_page_param(v, ui.vpage[v], i); break;
    case V_SPACE: p = ac_page_param(-1, ui.spage, i); break;
    case V_CHAIN: return CHAIN_K[ui.shift & 1][i];
    case V_SETUP: return SETUP_K[ui.setpage % SETUP_PAGES][i];
    default: break;
    }
    return p < 0 ? K_NONE : p;
}

static int knob_get(int k)
{
    const sq_step_t *s = cur_step();
    const sq_chain_t *c = cur_chain();
    switch (k) {
    case K_NOTE: return s->note;
    case K_GATE: return s->gate;
    case K_FLAG: return s->flags & (SF_ACC | SF_SLIDE);
    case K_CHORD: return s->chord;
    case K_SOCT: return s->flags & SF_UP ? 1 : s->flags & SF_DOWN ? -1 : 0;
    case K_LEN: return ebank()->len;
    case K_TIME: return ebank()->time;
    case K_EBANK: return ui.ebank[ui.voice];
    case K_CBANK: return ui.ent < c->count ? c->bank[ui.ent] : sv(ui.voice)->bank;
    case K_CREPS: return ui.ent < c->count ? c->reps[ui.ent] : 1;
    case K_CHON: return sv(ui.voice)->chain_on;
    case K_LINK: return ac_set.seq.link[ui.voice];
    case K_MSCENE: return ui.mscene;
    case K_MAP: return ac_set.seq.map[ui.voice][ui.mscene % SQ_NBANK];
    case K_SET: return proj.set;
    case K_NONE: return 0;
    default: return par_get(k);
    }
}

static void knob_range(int k, int *lo, int *hi)
{
    *lo = 0;
    switch (k) {
    case K_NOTE: *hi = 127; break;
    case K_GATE: *hi = 2; break;
    case K_FLAG: *hi = 3; break;
    case K_CHORD: *hi = SQ_NCHORD - 1; break;
    case K_SOCT: *lo = -1, *hi = 1; break;
    case K_LEN: *lo = 1, *hi = SQ_NSTEP; break;
    case K_TIME: *hi = SQ_NTIME - 1; break;
    case K_EBANK: case K_CBANK: case K_MSCENE: case K_MAP: *hi = SQ_NBANK - 1; break;
    case K_CREPS: *lo = 1, *hi = 8; break;
    case K_CHON: *hi = 1; break;
    case K_LINK: *hi = 2; break;
    case K_SET: *hi = AC_NSET - 1; break;
    case K_NONE: *hi = 0; break;
    default: *lo = ac_param_info(k)->lo, *hi = ac_param_info(k)->hi; break;
    }
}

static const char *knob_label(int k) { return k >= K_NOTE ? (k < K_NONE ? K_LABEL[k - K_NOTE] : "") : ac_param_info(k)->name; }

static void knob_text(int k, char *b)
{
    static const char *const GATE[3] = {"Rest", "Note", "Tie"};
    static const char *const FLAG[4] = {"-", "Acc", "Slide", "Both"};
    static const char *const LINK[3] = {"Off", "A", "B"};
    const sq_chain_t *c = cur_chain();
    int v = knob_get(k);
    b[0] = 0;
    switch (k) {
    case K_NOTE:
        if (cur_step()->gate == GT_REST)
            scpy(b, "--");
        else if (cur_step()->gate == GT_TIE)
            scpy(b, "Tie");
        else
            note_name(v, b);
        break;
    case K_GATE: scpy(b, GATE[v % 3]); break;
    case K_FLAG: scpy(b, FLAG[v & 3]); break;
    case K_CHORD: scpy(b, SQ_CHORD_NAME[(unsigned)v % SQ_NCHORD]); break;
    case K_SOCT: scpy(b, v > 0 ? "+1" : v < 0 ? "-1" : "0"); break;
    case K_LEN: itoa_u((uint32_t)v, b); break;
    case K_TIME: scpy(b, SQ_TIME_NAME[(unsigned)v % SQ_NTIME]); break;
    case K_EBANK: case K_MSCENE: case K_MAP: case K_SET: itoa_u((uint32_t)v + 1u, b); break;
    case K_CBANK:
        if (ui.ent < c->count)
            itoa_u((uint32_t)v + 1u, b);
        else
            scpy(b, "Add");
        break;
    case K_CREPS:
        if (ui.ent < c->count)
            itoa_u((uint32_t)v, scpy(b, "x"));
        else
            scpy(b, "-");
        break;
    case K_CHON: scpy(b, !c->count ? "Empty" : v ? "On" : "Off"); break;
    case K_LINK: scpy(b, LINK[v % 3]); break;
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
    ui.step = ui.ent = ui.mscene = 0;
    ui.mutes = 0;
    for (was = 0; was < SQ_NVOICE; was++)
        ui.ebank[was] = ac_set.seq.first[was];
    {
        char t[16];
        caps(t, ac_set.name, sizeof t);
        say(t, set_saved(s) ? "SAVED" : "AS IT CAME");
    }
}

static void knob_set(int k, int v)
{
    int lo, hi;
    sq_step_t *s = cur_step();
    sq_chain_t *c = cur_chain();
    knob_range(k, &lo, &hi);
    v = v < lo ? lo : v > hi ? hi : v;
    if (v == knob_get(k) && !(k == K_CBANK && ui.ent >= c->count))
        return;
    switch (k) {
    case K_NOTE:
        s->note = (uint8_t)v;
        if (s->gate == GT_REST)
            s->gate = GT_NOTE;
        break;
    case K_GATE: s->gate = (uint8_t)v; break;
    case K_FLAG: s->flags = (uint8_t)((s->flags & ~(SF_ACC | SF_SLIDE)) | (unsigned)v); break;
    case K_CHORD: s->chord = (uint8_t)v; break;
    case K_SOCT: s->flags = (uint8_t)((s->flags & ~(SF_UP | SF_DOWN)) | (v > 0 ? SF_UP : v < 0 ? SF_DOWN : 0u)); break;
    case K_LEN:
        ebank()->len = (uint8_t)v;
        if (ui.step >= v)
            ui.step = (uint8_t)(v - 1);
        break;
    case K_TIME: ebank()->time = (uint8_t)v; break;
    case K_EBANK: ui.ebank[ui.voice] = (uint8_t)v; return;
    case K_CBANK:
        if (ui.ent >= c->count) {                /* the slot after the last: a new entry */
            if (c->count >= SQ_NCHAIN)
                return;
            c->bank[c->count] = (uint8_t)v;
            c->reps[c->count] = 1;
            ui.ent = c->count;
            c->count++;
        } else {
            c->bank[ui.ent] = (uint8_t)v;
        }
        break;
    case K_CREPS:
        if (ui.ent >= c->count)
            return;
        c->reps[ui.ent] = (uint8_t)v;
        break;
    case K_CHON:
        if (!c->count) {
            say("NO CHAIN", "EDIT ADDS A BANK");
            return;
        }
        ac_chain(ui.voice, v);
        return;
    case K_LINK: ac_set.seq.link[ui.voice] = (uint8_t)v; break;
    case K_MSCENE: ui.mscene = (uint8_t)v; return;
    case K_MAP: ac_set.seq.map[ui.voice][ui.mscene % SQ_NBANK] = (uint8_t)v; break;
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

static int note_default(void)                    /* a note for a rest: the last note before it, or the root */
{
    static const int BASE[SQ_NVOICE] = {36, 60, 48};
    const sq_bank_t *b = ebank();
    int i;
    for (i = (int)ui.step; i >= 0; i--)
        if (b->step[i].gate != GT_REST)
            return b->step[i].note;
    return BASE[ui.voice] + ac_set.seq.root;
}

static void turn(int role, int k, int32_t e)
{
    int lo, hi;
    if (!e || k == K_NONE)
        return;
    if (k == K_NOTE && cur_step()->gate == GT_REST) {
        knob_set(K_NOTE, note_default());
        return;
    }
    knob_range(k, &lo, &hi);
    knob_set(k, knob_get(k) + accel(role, e, hi - lo));
}

/* ------------------------------------------------------------ the pages --- */
static void set_view(int v)
{
    char t[16];
    if (v == V_BANK && ui.view != V_BANK)        /* the Bank page opens on the banks playing */
        banks_to_playing();
    ui.view = (uint8_t)v;
    ui.help = 0;
    caps(t, VIEW_NAME[v], sizeof t);
    if (v == V_VOICE) {
        char u[16];
        caps(u, ac_page_name(ui.voice, ui.vpage[ui.voice]), sizeof u);
        say(t, u);
    } else if (v == V_SPACE) {
        char u[16];
        caps(u, ac_page_name(-1, ui.spage), sizeof u);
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

static void voice_say(int v, const char *b)
{
    char t[8];
    caps(t, AC_VOICE_NAME[v % SQ_NVOICE], sizeof t);
    say(t, b);
}

static void pick(int v, int b, int now)
{
    char t[24], *e;
    ac_pick(v, b, now, 0);
    if (ui.view == V_BANK)
        ui.ebank[v] = (uint8_t)b;
    e = itoa_u((uint32_t)b + 1u, scpy(t, "BANK "));
    scpy(e, !ac_playing ? "" : now ? " NOW" : " NEXT");
    voice_say(v, t);
}

static void roll(void)
{
    int v = ui.voice, b = ui.view == V_BANK ? ui.ebank[v] : sv(v)->bank;
    char t[16];
    ui.seed = ui.seed * 1664525u + 1013904223u + plat_ms();
    sq_roll(&ac_set.seq.bank[v][b % SQ_NBANK], v, ac_set.seq.root, ac_set.seq.scale, ui.seed);
    mark_dirty();
    bank_text("BANK ", b, t);
    say("ROLLED", t);
}

static void bank_copy(void)
{
    int v = ui.voice, b = ui.ebank[v], i;
    char t[16];
    for (i = 1; i < SQ_NBANK; i++) {
        int d = (b + i) % SQ_NBANK;
        if (bank_empty(&ac_set.seq.bank[v][d])) {
            ac_set.seq.bank[v][d] = ac_set.seq.bank[v][b];
            ui.ebank[v] = (uint8_t)d;
            mark_dirty();
            bank_text("TO BANK ", d, t);
            say("COPIED", t);
            return;
        }
    }
    say("NOT COPIED", "NO EMPTY BANK");
}

static void bank_clear(void)
{
    sq_bank_t *b = ebank();
    memset(b->step, 0, sizeof b->step);
    mark_dirty();
    say("CLEARED", 0);
}

static void chain_add(void)
{
    sq_chain_t *c = cur_chain();
    char t[16];
    if (c->count >= SQ_NCHAIN) {
        say("CHAIN FULL", 0);
        return;
    }
    c->bank[c->count] = (uint8_t)sv(ui.voice)->bank;
    c->reps[c->count] = 1;
    ui.ent = c->count;
    c->count++;
    mark_dirty();
    bank_text("BANK ", c->bank[ui.ent], t);
    say("CHAIN +", t);
}

static void chain_drop(void)
{
    sq_chain_t *c = cur_chain();
    if (!c->count)
        return;
    c->count--;
    if (ui.ent > c->count)
        ui.ent = c->count;
    if (!c->count && sv(ui.voice)->chain_on)
        ac_chain(ui.voice, 0);
    mark_dirty();
    say("CHAIN -", 0);
}

static void set_mutes(uint32_t m)
{
    int v;
    ui.mutes = (uint8_t)(m & 7u);
    for (v = 0; v < SQ_NVOICE; v++)
        ac_mute(v, ui.mutes >> v & 1u);
}

static void gm_open(void);
static void button(int b, int shift)
{
    int v = ui.voice, i;
    if (b == B_ENV && ui.view == V_VOICE) {
        ui.vpage[v] = (uint8_t)((ui.vpage[v] + 1) % ac_pages(v));
        set_view(V_VOICE);
        return;
    }
    if (b == B_LFO && ui.view == V_SPACE) {
        ui.spage = (uint8_t)((ui.spage + 1) % ac_pages(-1));
        set_view(V_SPACE);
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
        if (ui.rec && ui.view != V_BANK)
            set_view(V_BANK);
        say("REC", ui.rec ? "ON: THE KEYS WRITE" : "OFF");
        break;
    case B_EDIT:
        if (ui.view == V_BANK) {
            if (shift)
                bank_clear();
            else
                bank_copy();
        } else if (ui.view == V_CHAIN) {
            if (shift)
                chain_drop();
            else
                chain_add();
        } else if (ui.view == V_LIVE) {
            if (!cur_chain()->count) {
                voice_say(v, "NO CHAIN");
            } else {
                int on = !sv(v)->chain_on;
                ac_chain(v, on);
                voice_say(v, on ? "CHAIN ON" : "CHAIN OFF");
            }
        }
        break;
    case B_FX: {
        int on = !seq_is_on(v);
        ac_seq(v, on);
        voice_say(v, on ? "SEQUENCE ON" : "KEYS");
        break;
    }
    case B_OCTDN: case B_OCTUP: {
        int d = b == B_OCTUP ? 1 : -1;
        char t[8];
        if (shift && ui.view == V_BANK) {        /* SEL + OCT: the step a semitone */
            sq_step_t *s = cur_step();
            if (s->gate != GT_REST) {
                int n = s->note + d;
                s->note = (uint8_t)(n < 0 ? 0 : n > 127 ? 127 : n);
                mark_dirty();
                note_name(s->note, t);
                say("STEP", t);
            }
            break;
        }
        if (!shift && ac_playing && seq_is_on(v)) {   /* the sequence an octave, on its next step */
            int o = sv(v)->oct_to + d;
            o = o < -2 ? -2 : o > 2 ? 2 : o;
            ac_octave(v, o);
            t[0] = (char)(o < 0 ? '-' : '+'), t[1] = (char)('0' + (o < 0 ? -o : o)), t[2] = 0;
            voice_say(v, o ? t : "OCTAVE 0");
            break;
        }
        proj.oct = (int8_t)(proj.oct + d < -3 ? -3 : proj.oct + d > 3 ? 3 : proj.oct + d);
        t[0] = (char)(proj.oct < 0 ? '-' : '+'), t[1] = (char)('0' + (proj.oct < 0 ? -proj.oct : proj.oct)), t[2] = 0;
        say("KEYS OCTAVE", proj.oct ? t : "0");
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
    int n = 53 + k + 12 * proj.oct;              /* F3 */
    return n < 0 ? 0 : n > 127 ? 127 : n;
}

static void write_step(int n)                    /* REC on Bank: the step at the cursor, then the next */
{
    sq_step_t *s = cur_step();
    int len = ebank()->len ? ebank()->len : SQ_NSTEP;
    s->note = (uint8_t)n;
    s->gate = GT_NOTE;
    s->flags &= (uint8_t)~(SF_UP | SF_DOWN);
    ui.step = (uint8_t)((ui.step + 1) % len);
    mark_dirty();
}

static void note_on(int v, int n, int from_key, int k)
{
    if (ui.rec && ui.view == V_BANK && v == ui.voice) {
        write_step(n);
        if (ac_playing && seq_is_on(v))          /* heard when the sequence comes to it (not a transpose) */
            return;
    }
    if (from_key) {
        ui.key_voice[k] = (uint8_t)(v + 1);
        ui.key_note[k] = (uint8_t)n;
    } else {
        ui.midi_held[n] = (uint8_t)(v + 1);
    }
    ac_key(v, n, 1);
}

static void key_down(int k)
{
    if (ui.fxwin) {                              /* FX held: black keys 1-3 mute, white keys 1-3 solo */
        int w = white_of(k), b = black_of(k);
        if (b >= 0 && b < SQ_NVOICE) {
            set_mutes(ui.mutes ^ (1u << b));
        } else if (w >= 0 && w < SQ_NVOICE) {
            uint32_t solo = 7u & ~(1u << w);
            set_mutes(ui.mutes == solo ? 0u : solo);
        }
        return;
    }
    if (ui.btn >> B_SEL & 1u) {                  /* SEL + a white key: the voice's bank */
        int w = white_of(k);
        ui.btn_used |= 1u << B_SEL;
        if (w >= 0 && w < SQ_NBANK)
            pick(ui.voice, w, 0);
        return;
    }
    note_on(ui.voice, key_to_note(k), 1, k);
}
static void key_up(int k)
{
    if (ui.key_voice[k]) {
        ac_key(ui.key_voice[k] - 1, ui.key_note[k], 0);
        ui.key_voice[k] = 0;
    }
}

static void midi_in(void)
{
    uint32_t pkt;
    while (plat_midi_in(&pkt)) {
        uint32_t st = (pkt >> 8) & 0xFFu, n = (pkt >> 16) & 0x7Fu, vel = pkt >> 24;
        if (st == 0xF8u || st == 0xFAu || st == 0xFBu || st == 0xFCu) {
            ac_clock(st == 0xF8u ? AC_CLK_TICK : st == 0xFAu ? AC_CLK_START : st == 0xFBu ? AC_CLK_CONTINUE : AC_CLK_STOP);
        } else if (st == (0xB0u | AC_DUO_CH)) {  /* the other box, in a Duo */
            ac_midi_in(st, n, vel);
        } else if ((st & 0xF0u) == 0x90u && vel) {   /* a voice's channel plays it; any other, the cursor's */
            int v = (int)(((st & 15u) - (uint32_t)par_get(P_MCH) + 16u) & 15u);
            note_on(v < SQ_NVOICE ? v : ui.voice, (int)n, 0, 0);
        } else if ((st & 0xF0u) == 0x80u || (st & 0xF0u) == 0x90u) {
            if (ui.midi_held[n]) {
                ac_key(ui.midi_held[n] - 1, (int)n, 0);
                ui.midi_held[n] = 0;
            }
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
        if (btn == 1u << i && i != B_PLAY && i != B_FX && i != B_SEL && !(ui.btn_used & btn) && now - ui.down_t[i] >= HELP_HOLD &&
            (int32_t)(ui.turn_t - ui.down_t[i]) <= 0) {
            ui.help = (uint8_t)(i + 1);
            ui.btn_used |= btn;
        }
}

/* REMOTE (SEL + GLO): the panel plays ACD-1 in the browser over USB MIDI, and the FM-1 goes quiet, as on HYP-1,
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
            if (i != B_SEL && shift)              /* SEL as a shift: what it shifts acts now, and SEL does nothing */
                ui.btn_used |= 1u << B_SEL;
            if (i == B_PLAY) {
                button((int)i, shift);
                ui.btn_used |= m;
            }
        } else if (!(ui.btn_used & m)) {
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
        if ((btn >> B_HOME & 1u) || ui.view == V_LIVE) {     /* HOME held, or on Live: the tempo */
            char t[16];
            turn(EN_SELECT, P_TEMPO, e);
            mark_dirty();
            if (btn >> B_HOME & 1u)
                ui.btn_used |= 1u << B_HOME;
            ac_param_text(P_TEMPO, par_get(P_TEMPO), t);
            say("TEMPO", t);
        } else if (ui.view == V_BANK) {
            int len = ebank()->len ? ebank()->len : SQ_NSTEP;
            ui.step = (uint8_t)(((ui.step + e) % len + len) % len);
        } else if (ui.view == V_CHAIN) {
            int n = cur_chain()->count < SQ_NCHAIN ? cur_chain()->count + 1 : SQ_NCHAIN;
            ui.ent = (uint8_t)(((ui.ent + e) % n + n) % n);
        } else if (ui.view == V_VOICE) {
            int n = ac_pages(ui.voice);
            ui.vpage[ui.voice] = (uint8_t)((ui.vpage[ui.voice] + d + n) % n);
            set_view(V_VOICE);
        } else if (ui.view == V_SPACE) {
            int n = ac_pages(-1);
            ui.spage = (uint8_t)((ui.spage + d + n) % n);
            set_view(V_SPACE);
        } else if (ui.view == V_SETUP) {
            ui.setpage = (uint8_t)((ui.setpage + d + SETUP_PAGES) % SETUP_PAGES);
            set_view(V_SETUP);
        }
        ui.turn_t = plat_ms();
    }
    if ((e = plat_enc(EN_ALGO)) != 0) {
        int t = (int)ui.voice + (int)e;
        ui.voice = (uint8_t)(t < 0 ? 0 : t >= SQ_NVOICE ? SQ_NVOICE - 1 : t);
        if (ui.ent > cur_chain()->count)
            ui.ent = cur_chain()->count;
        voice_say(ui.voice, 0);
        ui.msg_until = plat_ms() + 600u;
        ui.turn_t = plat_ms();
    }
    if ((e = plat_enc(EN_PRESET)) != 0) {         /* the voice's bank: queued (SEL: now) */
        const sq_voice_t *p = sv(ui.voice);
        int base = p->queued >= 0 ? p->queued : p->bank;
        pick(ui.voice, (base + (e > 0 ? 1 : -1) + SQ_NBANK) % SQ_NBANK, shift);
        ui.turn_t = plat_ms();
    }
    if ((btn >> B_SAVE & 1u) && !ui.reset_done && ui.view == V_SETUP && plat_ms() - ui.down_t[B_SAVE] > RESET_HOLD) {
        int v;
        ui.reset_done = 1;
        ui.btn_used |= 1u << B_SAVE;
        ui.help = 0;
        set_recipe();
        for (v = 0; v < SQ_NVOICE; v++)
            ui.ebank[v] = ac_set.seq.first[v];
        ui.step = ui.ent = 0;
        say("AS IT CAME", "(SAVE TO KEEP)");
        mark_dirty();
    }
    ui.shift = (uint8_t)(shift && (ui.view == V_BANK || ui.view == V_CHAIN));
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

/* ------------------------------------------------------------- screen --- */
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

/* a voice's tag: its name on its colour */
static void tag(int32_t x, int32_t y, int v, int dim)
{
    char t[8];
    caps(t, AC_VOICE_NAME[v], sizeof t);
    cv_round(x, y, 44, 20, 5, dim ? K_LINE : VC(v));
    text_c(x + 22, y + 2, &FONT_B, t, dim ? K_DIM : K_BG);
}

static void draw_header(void)
{
    int msg = plat_ms() < ui.msg_until;
    uint32_t h = hash(hash(2166136261u, proj.set | (uint32_t)ui.voice << 4),
                      ac_playing | (uint32_t)(ui.dirty != 0) << 1 | (uint32_t)msg << 2 | (uint32_t)ui.rec << 3 | (uint32_t)ac_ext << 4 |
                          (uint32_t)par_get(P_THEME) << 5 | (uint32_t)par_get(P_TEMPO) << 8);
    if (ac_ext)
        h = hash(h, (uint32_t)(ac_bpm + 0.5f));
    if (msg)
        h = hash(hash(h, (uint32_t)ui.msg[0][0] << 8 | ui.msg[0][1] | (uint32_t)ui.msg[1][0] << 16 | (uint32_t)ui.msg[1][5] << 24),
                 ui.msg_until);
    else
        h = hash(h, (uint32_t)ac_set.name[0] | (uint32_t)ac_set.name[1] << 8 | (uint32_t)ac_set.name[2] << 16);
    if (h == ui.sig[0])
        return;
    ui.sig[0] = h;
    cv_begin(240, HDR_H, K_BG);
    if (msg) {
        int32_t x = cv_text(8, 6, &FONT_B, ui.msg[0], K_TEXT);
        cv_text(x + 8, 6, &FONT_B, ui.msg[1], K_HOT);
    } else {
        int32_t x = 234, w;
        char c[16];
        if (ui.dirty) {
            cv_round(x - 5, 12, 5, 5, 2, K_DIM);
            x -= 11;
        }
        if (ac_ext) {
            itoa_u((uint32_t)(ac_bpm + 0.5f), scpy(c, "EXT "));
        } else {
            itoa_u((uint32_t)par_get(P_TEMPO), c);
        }
        x -= text_w(&FONT_S, c);
        cv_text(x, 6, &FONT_S, c, ac_ext ? K_HOT : K_DIM);
        x -= 8;
        if (ac_playing) {                        /* a play triangle */
            int32_t j;
            x -= 9;
            for (j = 0; j < 5; j++)
                cv_rect(x + j, 9 + j, 1, 11 - 2 * j, K_ACC);
        } else {
            x -= 9;
            cv_rect(x, 10, 8, 8, K_DIM);
        }
        if (ui.rec) {
            x -= 30;
            cv_round(x, 7, 26, 15, 4, K_HOT);
            cv_text(x + 4, 6, &FONT_XS, "REC", K_BG);
        }
        w = text_w(&FONT_B, "8") + 12;
        cv_round(4, 4, w, 20, 6, K_ACC);
        c[0] = (char)('1' + proj.set), c[1] = 0;
        cv_text(10, 6, &FONT_B, c, K_BG);
        caps(c, ac_set.name, sizeof c);
        if (text_w(&FONT_S, c) > x - w - 16)
            c[10] = 0;
        cv_text(w + 10, 6, &FONT_S, c, K_TEXT);
    }
    cv_blit(0, 0);
}

/* ------------------------------------------------------------- LIVE --- */
/* three lanes of 48 px: the voice's tag, its bank (and the one waiting, blinking), its state on the right
 * (chain, octave, link, KEYS or SEQ, mute); then its bank's sixteen steps and the one playing */
#define LANE_H 48
static void draw_live(void)
{
    int v, i;
    for (v = 0; v < SQ_NVOICE; v++) {
        const sq_voice_t *p = sv(v);
        const sq_bank_t *b = &ac_set.seq.bank[v][p->bank % SQ_NBANK];
        int32_t y = v * LANE_H, x;
        uint16_t vc = VC(v);
        int muted = ui.mutes >> v & 1u, on = seq_is_on(v);
        char t[16];
        if (v == ui.voice)
            cv_round(2, y + 1, 236, LANE_H - 2, 6, K_PANEL);
        tag(6, y + 4, v, muted);
        bank_text("B", p->bank, t);
        x = cv_text(58, y + 6, &FONT_B, t, K_TEXT) + 6;
        if (p->queued >= 0) {
            bank_text("> ", p->queued, t);
            cv_text(x, y + 6, &FONT_B, t, blink() ? K_HOT : K_DIM);
        }
        x = 232;                                 /* the right side, from the right */
        {
            const char *m = muted ? "MUTE" : on ? "SEQ" : "KEYS";
            x -= text_w(&FONT_XS, m);
            cv_text(x, y + 7, &FONT_XS, m, muted || !on ? K_HOT : K_DIM);
            x -= 6;
        }
        if (ac_set.seq.link[v]) {
            t[0] = (char)('A' + ac_set.seq.link[v] - 1), t[1] = 0;
            x -= 14;
            cv_round(x, y + 8, 13, 14, 3, K_COLD);
            text_c(x + 7, y + 7, &FONT_XS, t, K_BG);
            x -= 5;
        }
        if (p->oct_to) {
            t[0] = (char)(p->oct_to < 0 ? '-' : '+'), t[1] = (char)('0' + (p->oct_to < 0 ? -p->oct_to : p->oct_to)), t[2] = 0;
            x -= text_w(&FONT_S, t);
            cv_text(x, y + 6, &FONT_S, t, p->oct_to != p->oct ? K_HOT : K_ACC);
            x -= 6;
        }
        if (p->chain_on && ac_set.seq.chain[v].count) {
            char *e = itoa_u((uint32_t)p->chain_pos + 1u, scpy(t, "C "));
            *e++ = '/';
            itoa_u(ac_set.seq.chain[v].count, e);
            x -= text_w(&FONT_XS, t);
            cv_text(x, y + 7, &FONT_XS, t, K_DIM);
        }
        for (i = 0; i < SQ_NSTEP; i++) {
            const sq_step_t *s = &b->step[i];
            int32_t cx = 8 + i * 14, cy = y + 28;
            uint16_t c;
            int here = ac_playing && on && p->step == i;
            if (i >= b->len) {
                cv_rect(cx + 2, cy + 6, 8, 2, K_LINE);
                continue;
            }
            if (s->gate == GT_REST) {
                cv_round(cx, cy, 12, 14, 2, here ? K_DIM : mix(K_BG, K_LINE, 10));
            } else {
                c = s->flags & SF_ACC ? vc : mix(vc, K_BG, 6);
                if (!on || muted)
                    c = mix(c, K_BG, 10);
                if (here)
                    c = mix(c, K_TEXT, 6);
                if (s->gate == GT_TIE && i)
                    cv_rect(cx - 2, cy + 3, 2, 8, c);
                cv_round(cx, cy + (s->flags & SF_UP ? 0 : s->flags & SF_DOWN ? 4 : 2), 12, 12, 2, c);
                if (s->flags & SF_SLIDE)
                    cv_rect(cx + 6, cy + 14, 8, 2, c);
            }
            if (here)
                cv_rect(cx, cy + 17, 12, 2, K_TEXT);
        }
    }
}

/* ------------------------------------------------------------- BANK --- */
/* the voice's bank shown: sixteen cells, two rows of eight: the step's number, its note (or a tie), its accent,
 * slide and octave (the pad: its chord). The cursor boxed; the step playing marked on top */
static void draw_bank(void)
{
    int v = ui.voice, eb = ui.ebank[v] % SQ_NBANK, i;
    const sq_bank_t *b = &ac_set.seq.bank[v][eb];
    const sq_voice_t *p = sv(v);
    int here = ac_playing && seq_is_on(v) && p->bank == eb;
    uint16_t vc = VC(v);
    char t[24];
    int32_t x;
    tag(4, 0, v, 0);
    bank_text("BANK ", eb, t);
    x = cv_text(56, 2, &FONT_B, t, K_TEXT) + 8;
    if (p->bank == eb)
        cv_text(x, 3, &FONT_XS, "PLAYING", K_ACC);
    else if (p->queued == eb)
        cv_text(x, 3, &FONT_XS, "NEXT", blink() ? K_HOT : K_DIM);
    {
        char *e = itoa_u(b->len, t);
        e = scpy(e, " x ");
        scpy(e, SQ_TIME_NAME[b->time % SQ_NTIME]);
        cv_text(236 - text_w(&FONT_XS, t), 3, &FONT_XS, t, K_DIM);
    }
    for (i = 0; i < SQ_NSTEP; i++) {
        const sq_step_t *s = &b->step[i];
        int32_t cx = 4 + (i % 8) * 29, cy = 26 + (i / 8) * 59, w = 27, h = 54;
        int in = i < b->len, rest = s->gate == GT_REST;
        uint16_t bg = !in ? K_BG : rest ? K_PANEL : s->flags & SF_ACC ? vc : mix(vc, K_PANEL, 6);
        uint16_t fg = !in || rest ? K_DIM : K_BG;
        if (in)
            cv_round(cx, cy, w, h, 4, bg);
        else
            box(cx, cy, w, h, 1, K_LINE);
        if (here && p->step == i)
            cv_rect(cx + 3, cy + 2, w - 6, 3, K_TEXT);
        itoa_u((uint32_t)i + 1u, t);
        text_c(cx + w / 2, cy + 4, &FONT_XS, t, fg);
        if (in && !rest) {
            if (s->gate == GT_TIE)
                scpy(t, "TIE");
            else
                note_name(s->note, t);
            text_c(cx + w / 2, cy + 19, text_w(&FONT_S, t) <= w ? &FONT_S : &FONT_XS, t, fg);
            if (v == SQ_PAD) {
                if (s->chord)
                    text_c(cx + w / 2, cy + 35, &FONT_XS, SQ_CHORD_NAME[s->chord % SQ_NCHORD], fg);
            } else {
                char *e = t;
                if (s->flags & SF_ACC)
                    *e++ = 'A';
                if (s->flags & SF_SLIDE)
                    *e++ = 'S';
                *e = 0;
                text_c(cx + w / 2, cy + 35, &FONT_XS, t, fg);
            }
            if (s->flags & (SF_UP | SF_DOWN)) {  /* the octave: a bar at the top or the bottom */
                cv_rect(cx + 4, s->flags & SF_UP ? cy + 8 : cy + h - 4, w - 8, 2, fg);
            }
        } else if (in) {
            text_c(cx + w / 2, cy + 19, &FONT_S, "-", K_LINE);
        }
        if (i == ui.step)
            box(cx - 1, cy - 1, w + 2, h + 2, 2, ui.rec ? K_HOT : K_TEXT);
    }
}

/* ------------------------------------------------------------- VOICE, SPACE --- */
static void draw_tabs(int v, int page, uint16_t c)
{
    int n = ac_pages(v), i;
    int32_t w = 236 / n;
    for (i = 0; i < n; i++) {
        int32_t x = 2 + i * w;
        char t[12];
        caps(t, ac_page_name(v, i), sizeof t);
        if (i == page)
            cv_round(x + 1, 2, w - 2, 20, 5, c);
        text_c(x + w / 2, 4, &FONT_XS, t, i == page ? K_BG : K_DIM);
    }
}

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

static void draw_adsr(int32_t y0, int32_t h, float a, float d, float s, float r, uint16_t c)
{
    int32_t base = y0 + h - 2, top = y0 + 6, ys = base - (int32_t)(s * (float)(base - top));
    int32_t xa = 8 + 2 + (int32_t)(a * 56.0f), xd = xa + 2 + (int32_t)(d * 56.0f), xs = xd + 40,
            xr = xs + 2 + (int32_t)(r * 56.0f), x, yp = base;
    for (x = 8; x <= xr && x < 232; x++) {
        int32_t y = x <= xa ? base + (top - base) * (x - 8) / (xa - 8)
                  : x <= xd ? top + (ys - top) * (x - xa) / (xd - xa)
                  : x <= xs ? ys
                  : ys + (base - ys) * (x - xs) / (xr - xs);
        col(x, y, yp, base, c, mix(K_BG, c, 4));
        yp = y;
    }
}

static void draw_bars(int v, int page, int32_t y0, int32_t h, uint16_t c)
{
    int i;
    for (i = 0; i < 4; i++) {
        int k = ac_page_param(v, page, i);
        int32_t x = 14 + i * 56, hf;
        char t[12];
        if (k < 0)
            continue;
        cv_round(x, y0, 40, h - 16, 4, K_PANEL);
        hf = (int32_t)(knorm(k) * (float)(h - 16));
        if (hf > 2)
            cv_round(x, y0 + h - 16 - hf, 40, hf, 4, c);
        caps(t, ac_param_info(k)->name, sizeof t);
        text_c(x + 20, y0 + h - 15, &FONT_XS, t, K_DIM);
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

/* the key: an octave of keys, the scale's lit, the root brightest */
static void draw_scale(int32_t y0, uint16_t c)
{
    int root = ac_set.seq.root % 12, i;
    uint32_t pool = SQ_SCALE_POOL[ac_set.seq.scale % SQ_NSCALE];
    for (i = 0; i < 12; i++) {
        int in = pool >> ((i - root + 12) % 12) & 1u;
        int32_t x = 6 + i * 19;
        uint16_t bg = i == root ? K_HOT : in ? c : K_PANEL;
        cv_round(x, y0, 17, 48, 4, bg);
        text_c(x + 9, y0 + 52, &FONT_XS, AC_NOTE_NAME[i], in ? K_TEXT : K_DIM);
    }
}

static void draw_voice(void)
{
    int v = ui.voice, page = ui.vpage[v] % ac_pages(v);
    const char *name = ac_page_name(v, page);
    uint16_t c = VC(v);
    draw_tabs(v, page, c);
    if (name[0] == 'F' && name[1] == 'i') {      /* Filter: knobs 1 and 2 are cutoff and resonance */
        draw_filter(30, 110, knorm(ac_page_param(v, page, 0)), knorm(ac_page_param(v, page, 1)), v == SQ_BASS ? 4 : 2,
                    c, v == SQ_BASS && ac_playing ? ac_cutoff_hz() : 0.0f);
    } else if (name[0] == 'A' && name[1] == 'm') {   /* Amp: attack, decay, sustain, release */
        draw_adsr(30, 110, knorm(ac_page_param(v, page, 0)), knorm(ac_page_param(v, page, 1)),
                  knorm(ac_page_param(v, page, 2)), knorm(ac_page_param(v, page, 3)), c);
    } else {
        draw_bars(v, page, 32, 108, c);
    }
}

static void draw_space(void)
{
    int page = ui.spage % ac_pages(-1);
    draw_tabs(-1, page, K_ACC);
    if (page == 0)
        draw_taps(30, 110, K_COLD);
    else if (page == 2)
        draw_scale(44, K_COLD);
    else
        draw_bars(-1, page, 32, 108, K_COLD);
}

/* ------------------------------------------------------------- CHAIN --- */
/* the voice's chain: sixteen entries (a bank, its repeats), the entry playing lit; then the link's map */
static void draw_chain(void)
{
    int v = ui.voice, i;
    const sq_chain_t *c = cur_chain();
    const sq_voice_t *p = sv(v);
    uint16_t vc = VC(v);
    char t[24];
    int32_t x;
    tag(4, 0, v, 0);
    x = cv_text(56, 2, &FONT_B, "CHAIN", K_TEXT) + 8;
    cv_text(x, 3, &FONT_XS, !c->count ? "EMPTY" : p->chain_on ? "ON" : "OFF", p->chain_on ? K_ACC : K_DIM);
    {
        static const char *const L[3] = {"NO LINK", "LINK A", "LINK B"};
        const char *l = L[ac_set.seq.link[v] % 3];
        cv_text(236 - text_w(&FONT_XS, l), 3, &FONT_XS, l, ac_set.seq.link[v] ? K_COLD : K_DIM);
    }
    for (i = 0; i < SQ_NCHAIN; i++) {
        int32_t cx = 4 + (i % 4) * 59, cy = 26 + (i / 4) * 24, w = 55, h = 21;
        if (i < c->count) {
            int now = p->chain_on && p->chain_pos == i;
            char *e = itoa_u((uint32_t)c->bank[i] + 1u, scpy(t, "B"));
            if (c->reps[i] > 1)
                itoa_u(c->reps[i], scpy(e, " x"));
            cv_round(cx, cy, w, h, 4, now ? vc : K_PANEL);
            text_c(cx + w / 2, cy + 2, &FONT_S, t, now ? K_BG : K_TEXT);
        } else if (i == c->count) {
            box(cx, cy, w, h, 1, K_LINE);
            text_c(cx + w / 2, cy + 2, &FONT_S, "+", K_DIM);
        } else {
            cv_rect(cx + w / 2 - 4, cy + h / 2, 8, 1, K_LINE);
        }
        if (i == ui.ent)
            box(cx - 2, cy - 2, w + 4, h + 4, 2, K_TEXT);
    }
    {
        int linked = ac_set.seq.link[v] != 0, b;
        cv_text(4, 126, &FONT_XS, "MAP", linked ? K_DIM : K_LINE);
        for (b = 0; b < SQ_NBANK; b++) {
            int32_t cx = 36 + b * 20;
            int sc = ui.shift && b == ui.mscene;
            itoa_u((uint32_t)ac_set.seq.map[v][b] + 1u, t);
            cv_round(cx, 124, 18, 18, 3, sc ? K_ACC : linked ? K_PANEL : K_BG);
            text_c(cx + 9, 125, &FONT_XS, t, sc ? K_BG : linked ? K_TEXT : K_LINE);
        }
    }
}

/* ------------------------------------------------------------- SETUP --- */
/* the five sets (the one open lit, SAVED or AS IT CAME), and the five themes' swatches */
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
        cv_round(x - 1, 111, 42, 24, 5, K_LINE);    /* (a rim: yellow's swatch shows on yellow) */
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
    case B_HOME: L("LIVE: THE THREE VOICES"); L("ALGORITHM THE VOICE"); L("PRESETS ITS BANK"); L("SEL + HOME: SQUELCH GAME"); break;
    case B_SEQ: L("THE BANK: SELECT THE STEP,"); L("KNOBS NOTE, GATE, ACCENT"); L("AND SLIDE, OCTAVE; SEL +"); L("KNOBS: LENGTH, TIME, BANK"); break;
    case B_ENV: L("THE VOICE'S SOUND"); L("AGAIN: ITS NEXT PAGE"); L("(FILTER, DRIVE, OSC,"); L("AMP, MOD, SENDS)"); break;
    case B_LFO: L("THE SPACE: DELAY,"); L("REVERB, DRIVE, DJ FILTER,"); L("SWING, THE KEY"); L("AGAIN: THE NEXT PAGE"); break;
    case B_ARP: L("THE CHAIN: EDIT ADDS"); L("THE BANK PLAYING, SEL +"); L("EDIT TAKES THE LAST OFF"); L("SEL + KNOBS: THE LINK'S MAP"); break;
    case B_GLO: L("SETUP: SET, THEME, LIGHTS,"); L("MIDI OUT. AGAIN: CHANNEL,"); L("TUNE, SYNC, DUO"); L("SEL + GLO: REMOTE"); break;
    case B_EDIT: L("BANK: COPY TO AN EMPTY ONE"); L("(SEL: CLEAR IT)"); L("CHAIN: ADD (SEL: TAKE OFF)"); L("LIVE: THE CHAIN ON / OFF"); break;
    case B_REC: L("THE KEYS WRITE STEPS,"); L("THE CURSOR MOVES ON"); L("SEL + REC: ROLL A NEW"); L("LINE INTO THE BANK"); break;
    case B_OCTDN: L("PLAYING: THE SEQUENCE AN"); L("OCTAVE DOWN; ELSE THE KEYS"); L("SEL: THE STEP A SEMITONE"); L("WITH OCT+, 5 S: UPDATE MODE"); break;
    case B_OCTUP: L("PLAYING: THE SEQUENCE AN"); L("OCTAVE UP; ELSE THE KEYS"); L("SEL: THE STEP A SEMITONE"); L("WITH OCT-, 5 S: UPDATE MODE"); break;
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

/* FX held: the three voices, mute (black keys) and solo (white keys) */
static void draw_fxwin(void)
{
    int v;
    cv_text(8, 0, &FONT_B, "MUTES", K_TEXT);
    cv_text(76, 2, &FONT_XS, "BLACK: MUTE  WHITE: SOLO", K_DIM);
    for (v = 0; v < SQ_NVOICE; v++) {
        int32_t x = 8 + v * 77;
        int muted = ui.mutes >> v & 1u;
        char s[8];
        cv_round(x, 26, 70, 108, 6, muted ? K_PANEL : VC(v));
        caps(s, AC_VOICE_NAME[v], sizeof s);
        text_c(x + 35, 50, &FONT_L, s, muted ? K_DIM : K_BG);
        text_c(x + 35, 100, &FONT_S, muted ? "MUTE" : "ON", muted ? K_HOT : K_BG);
    }
}

static void draw_main(void)
{
    uint32_t h, k;
    int v;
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
    /* what the main shows: the view and its cursors, the set (all of it, hashed), the sequencer's state, the
     * device's settings: drawn only when that changed */
    h = hash(2166136261u, ui.view | (uint32_t)ui.voice << 4 | (uint32_t)ui.step << 8 | (uint32_t)ui.ent << 13 |
                              (uint32_t)ui.mscene << 18 | (uint32_t)ui.shift << 22 | (uint32_t)ui.rec << 23 |
                              (uint32_t)ui.mutes << 24 | (uint32_t)ac_playing << 27 | (uint32_t)blink() << 28);
    h = hash(h, ui.vpage[0] | ui.vpage[1] << 4 | ui.vpage[2] << 8 | ui.spage << 12 | ui.setpage << 16 | (uint32_t)proj.set << 20 |
                    ui.saves << 24);
    for (v = 0; v < SQ_NVOICE; v++) {
        const sq_voice_t *p = sv(v);
        h = hash(h, (uint32_t)p->bank | (uint32_t)(p->queued + 1) << 4 | (uint32_t)(p->step + 1) << 8 |
                        (uint32_t)p->chain_on << 13 | (uint32_t)p->chain_pos << 14 | (uint32_t)(p->oct + 2) << 19 |
                        (uint32_t)(p->oct_to + 2) << 22 | (uint32_t)p->seq_on << 25 | (uint32_t)p->seq_on_to << 26 |
                        (uint32_t)ui.ebank[v] << 27);
    }
    {
        const uint32_t *w = (const uint32_t *)(const void *)&ac_set;
        for (k = 0; k < sizeof ac_set / 4u; k++)
            h = hash(h, w[k]);
        for (k = 0; k < (uint32_t)NDEV; k++)
            h = hash(h, (uint32_t)proj.dev[k]);
    }
    if (ui.view == V_VOICE && ui.voice == SQ_BASS && ac_playing)
        h = hash(h, (uint32_t)(ac_cutoff_hz() * 0.05f));
    if (h == ui.sig[1])
        return;
    ui.sig[1] = h;
    cv_begin(240, MAIN_H, K_BG);
    switch (ui.view) {
    case V_BANK: draw_bank(); break;
    case V_VOICE: draw_voice(); break;
    case V_SPACE: draw_space(); break;
    case V_CHAIN: draw_chain(); break;
    case V_SETUP: draw_setup(); break;
    default: draw_live(); break;
    }
    cv_blit(0, MAIN_Y);
}

/* the knob strip: a rule with the page's name (and the voice's), a cell a knob */
static void draw_knobs(void)
{
    uint32_t h = hash(2166136261u, ui.view | (uint32_t)ui.touched << 8 | (uint32_t)ui.voice << 12 | (uint32_t)par_get(P_THEME) << 20 |
                                       (uint32_t)ui.shift << 28), i;
    int now_touch = plat_ms() < ui.touch_until, voiced = ui.view != V_SPACE && ui.view != V_SETUP;
    for (i = 0; i < 4; i++) {
        int k = view_knob((int)i);
        h = hash(h, (uint32_t)knob_get(k) | (uint32_t)k << 16);
    }
    h = hash(h, (uint32_t)now_touch | (uint32_t)ui.vpage[ui.voice] << 1 | (uint32_t)ui.spage << 4 | (uint32_t)ui.setpage << 7 |
                    (uint32_t)ui.step << 9 | (uint32_t)ui.ent << 14 | (uint32_t)cur_step()->gate << 19 |
                    (uint32_t)cur_chain()->count << 21 | (uint32_t)ui.ebank[ui.voice] << 26);
    if (h == ui.sig[2])
        return;
    ui.sig[2] = h;
    cv_begin(240, KNB_H, K_BG);
    {
        char t[32], u[16], *e;
        int32_t xt;
        caps(t, VIEW_NAME[ui.view], 16);
        for (e = t; *e; e++)
            ;
        if (voiced) {
            e = scpy(e, " - ");
            caps(u, AC_VOICE_NAME[ui.voice], sizeof u);
            e = scpy(e, u);
        }
        if (ui.view == V_VOICE || ui.view == V_LIVE || ui.view == V_SPACE) {
            int vv = ui.view == V_SPACE ? -1 : ui.voice;
            e = scpy(e, " ");
            caps(u, ac_page_name(vv, ui.view == V_LIVE ? live_page(vv) : vv < 0 ? ui.spage : ui.vpage[vv]), sizeof u);
            scpy(e, u);
        } else if (ui.view == V_BANK) {
            e = scpy(e, " STEP ");
            itoa_u((uint32_t)ui.step + 1u, e);
        } else if (ui.view == V_SETUP) {
            scpy(e, ui.setpage ? " - DEVICE" : "");
        }
        xt = 236 - text_w(&FONT_XS, t);
        cv_rect(4, 5, xt - 10, 1, K_LINE);
        cv_text(xt, -1, &FONT_XS, t, voiced ? VC(ui.voice) : K_ACC);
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
            for (j = 0; j < AC_NTHEMES; j++)
            {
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

/* the lights: the page's button, PLAY, REC, FX while the voice's sequence plays; the keys: the scale (the
 * voice's note flickering it off as it plays). SEL held: white keys 1-10 the voice's banks (those with notes
 * lit, the one playing blinking). FX held: black keys 1-3 the voices not muted */
static void leds(void)
{
    uint32_t b = 0, k = 0, i;
    int v = ui.voice;
    if (ui.fxwin) {
        for (i = 0; i < SQ_NVOICE; i++)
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
    if (seq_is_on(v))
        b |= 1u << B_FX;
    if (ui.btn >> B_SEL & 1u) {
        b |= 1u << B_SEL;
        for (i = 0; i < SQ_NBANK; i++) {
            int on = !bank_empty(&ac_set.seq.bank[v][i]);
            if ((int)i == sv(v)->bank || (int)i == sv(v)->queued)
                on = blink();
            if (on)
                k |= 1u << WHITE_KEY[i];
        }
    } else if (par_get(P_LEDS)) {
        uint32_t pool = SQ_SCALE_POOL[ac_set.seq.scale % SQ_NSCALE];
        int root = ac_set.seq.root % 12;
        for (i = 0; i < NKEYS; i++)
            if (pool >> ((5u + i + 12u - (uint32_t)root) % 12u) & 1u)
                k |= 1u << i;
        if (ac_playing && ac_glow[v] > 0.6f)     /* the voice's note: its key flickers off */
            for (i = 0; i < NKEYS; i++)
                if ((int)((53 + (int)i + 12 * proj.oct) % 12) == ac_note[v] % 12)
                    k &= ~(1u << i);
    }
    plat_play_red(ac_playing && ui.rec);
    plat_glow(par_get(P_LEDS) == 1);
    plat_leds(b, k);
}

/* THE BOOT CARDS (as HYP-1's, GRAV-1's and BIT-1's). First RedtailWorks: a pixel red panda on the name; then
 * ACD-1 in big pixel letters, acid yellow over a black shadow, the sixteen steps lighting in the voices'
 * colours. Any button or key: straight in. They keep their own colours under every theme. */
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

/* the ACD-1 card: big 5 x 7 pixel letters (6 px a pixel) */
#define BIG_N 5
static const uint8_t BIG_GLYPH[BIG_N][7] = {
    {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11},  /* A */
    {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E},  /* C */
    {0x1E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1E},  /* D */
    {0x00, 0x00, 0x00, 0x0E, 0x00, 0x00, 0x00},  /* - */
    {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E},  /* 1 */
};
#define SPLASH_STEP_Y 184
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
                        cv_rect(gx, gy, 6, 6, pass ? (r < 2 ? RGB(255, 246, 150) : SPL_ACID) : RGB(90, 70, 6));
                    }
    text_c(120, 70, &FONT_S, "A LIVE", RGB(240, 236, 220));
    text_c(120, 88, &FONT_S, "ACID BOX", RGB(240, 236, 220));
    text_c(120, 112, &FONT_XS, EN_VERSION[0] == 'D' ? "EXPERIMENTAL" : "EXPERIMENTAL  //  " EN_VERSION, SPL_ACID);
    cv_blit(0, 24);
    for (c = 0; c < 16; c++)
        lcd_fill(8 + c * 14, SPLASH_STEP_Y, 11, 11, SPL_LINE);
}

static void splash_tick(void)
{
    static const uint16_t STEP_C[3] = {RGB(250, 222, 30), RGB(255, 60, 40), RGB(200, 110, 255)};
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
        lcd_fill(8 + ui.splash_step * 14, SPLASH_STEP_Y, 11, 11, STEP_C[ui.splash_step * 3u / 16u]);
    for (i = 0; i < n; i++)
        k |= 1u << WHITE_KEY[i];
    plat_glow(1);
    plat_leds(n ? 1u << B_PLAY : 0u, k);
}

/* SQUELCH (game.c): what falls is the line the cursor voice plays (ALGORITHM picks it before you start), each
 * note in one of four lanes by its pitch, the lowest notes of the bank on the left. A voice off its sequence, or
 * muted, gives no notes. */
static const sq_bank_t *gm_bank(void) { return &ac_set.seq.bank[ui.voice][ac_sq.v[ui.voice].bank % SQ_NBANK]; }
static int gm_step(void) { return ac_playing && ac_sq.v[ui.voice].seq_on ? ac_sq.v[ui.voice].step : -1; }
static int gm_len(void) { int l = gm_bank()->len; return l < 1 ? 16 : l; }
static int gm_per_beat(void)
{
    static const uint8_t PB[SQ_NTIME] = {4, 6, 2, 8};
    return PB[gm_bank()->time % SQ_NTIME];
}
static int gm_note(int lane, int i)
{
    const sq_bank_t *b = gm_bank();
    int lo = 127, hi = 0, k, n = gm_len(), l;
    if (!ac_sq.v[ui.voice].seq_on || ac_sq.v[ui.voice].mute || b->step[i % SQ_NSTEP].gate != GT_NOTE)
        return 0;
    for (k = 0; k < n && k < SQ_NSTEP; k++)
        if (b->step[k].gate == GT_NOTE) {
            lo = b->step[k].note < lo ? b->step[k].note : lo;
            hi = b->step[k].note > hi ? b->step[k].note : hi;
        }
    l = (b->step[i % SQ_NSTEP].note - lo) * 4 / (hi - lo + 1);
    return l == lane;
}
static uint16_t gm_col(int lane)
{
    uint16_t c[4];
    c[0] = VC(ui.voice), c[1] = K_HOT, c[2] = K_COLD, c[3] = mix(VC(ui.voice), K_HOT, 8);
    return c[lane & 3];
}
static const char *gm_lane_name(int lane) { static const char *const N[4] = {"LOW", "MID", "HIGH", "TOP"}; return N[lane]; }
static const char *gm_what(void)
{
    static const char *const W[SQ_NVOICE] = {"THE BASS LINE AS IT PLAYS", "THE LEAD AS IT PLAYS", "THE PAD AS IT PLAYS"};
    return W[ui.voice % SQ_NVOICE];
}
#include "game.c"

/* DUO (acd.h): as the lead, about once a second who leads and the key, and each bank the bass picks as it
 * happens (its linked voices go with it); as the follow, the same picked here. A fill means nothing to ACD-1. */
static struct { uint32_t hello_t, heard, sections, seen_t; int queued, peer_said; } duo;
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
        if (ac_sq.v[0].queued != duo.queued) {
            duo.queued = ac_sq.v[0].queued;
            if (ac_sq.v[0].queued >= 0)
                ac_duo(AC_CC_SECTION, ac_sq.v[0].queued | (ac_sq.v[0].qnow ? 64 : 0));
        }
        return;
    }
    if (mode != AC_DUO_FOLLOW) {                 /* not following: what came in is old news by the time it is */
        duo.heard = ac_duo_heard, duo.sections = ac_duo_sections;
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
        ac_pick(0, (ac_duo_section & 15) % SQ_NBANK, (ac_duo_section & 64) != 0, 0);
    }
}

void ui_init(void)
{
    int v;
    memset(&ui, 0, sizeof ui);
    ui.touched = -1;
    duo.queued = -1;
    ui.boot_t = plat_ms();
    ui.seed = 0xAC1D0001u;
    for (v = 0; v < SQ_NVOICE; v++)
        ui.ebank[v] = ac_set.seq.first[v];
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

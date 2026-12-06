/* SPDX-License-Identifier: GPL-3.0-only */
/* The instrument (acd.h): RTM-8, a drum and bass box. The plate reverb, the ping-pong echo and the command queue
 * are AMB-1's (Charles Vestal), by way of BIT-1 and ACD-1; the acid bass is ACD-1's; the drums and the sequencer
 * are RTM-8's own (drums.c, rtseq.c). */
#include "acd.h"
#include "acid.h"
#include "drums.h"
#include "vox.h"
#include "fastmath.h"

#ifdef EN_HOST
#define AC_POOL
#else
#define AC_POOL __attribute__((section(".pool")))
#endif
#define BARRIER() __asm__ volatile("" ::: "memory")

const char *const AC_TRACK_NAME[RS_NTRACK] = { "Kick", "Snare", "Closed Hat", "Open Hat", "Clap", "Perc",
                                               "Bass", "Accent" };
const char *const AC_TRACK_SHORT[RS_NTRACK] = { "BD", "SD", "CH", "OH", "CP", "PC", "BS", "AC" };
const char *const AC_THEME_NAME[AC_NTHEMES] = { "Yellow", "Green", "Purple", "Blue", "Red" };
const char *const AC_NOTE_NAME[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };

/* ------------------------------------------------------------ parameters --- */
#define DRUM(t, d, tn, l, s) { "Tune", -50, 50, 0 }, { "Decay", 0, 100, d }, { "Tone", 0, 100, tn }, \
    { "Level", 0, 100, l }, { "Model", 0, DR_NMODEL - 1, 0 }, { "Delay", 0, 100, 0 }, { "Reverb", 0, 100, s }, \
    { "Pan", -50, 50, t }
static const ac_param_t PARAMS[P_NPARAMS] = {
    { "Tempo", 40, 240, 124 }, { "Accent", 0, 100, 60 }, { "Sidechain", 0, 100, 25 }, { "Drive", 0, 100, 0 },
    { "Filter", -100, 100, 0 }, { "Time", 1, 8, 3 }, { "Feedback", 0, 95, 35 }, { "Tone", 0, 100, 50 },
    { "Size", 0, 100, 45 }, { "Key", 0, 11, 9 },
    /* the drums: kick, snare, closed hat, open hat, clap, perc (pan, decay, tone, level, reverb) */
    DRUM(0, 50, 50, 85, 0), DRUM(0, 45, 55, 75, 12), DRUM(-12, 40, 50, 65, 4), DRUM(12, 45, 50, 60, 8),
    DRUM(-6, 45, 50, 70, 18), DRUM(18, 50, 50, 65, 10),
    /* the bass */
    { "Cutoff", 0, 100, 30 }, { "Reso", 0, 100, 65 }, { "Env Mod", 0, 100, 55 }, { "Decay", 0, 100, 35 },
    { "Accent", 0, 100, 60 }, { "Drive", 0, 100, 20 }, { "Tune", -12, 12, 0 }, { "Slide", 20, 200, 60 },
    { "Wave", 0, 1, 0 }, { "Level", 0, 100, 75 }, { "Delay", 0, 100, 10 }, { "Reverb", 0, 100, 4 },
    { "Pan", -50, 50, 0 }, { "Tone", 0, 100, 100 },
    /* the device */
    { "Tune", -50, 50, 0 }, { "Sync", 0, 1, 1 }, { "MIDI Out", 0, 3, AC_MIDI_BOTH }, { "Channel", 0, 13, 0 },
    { "Theme", 0, AC_NTHEMES - 1, TH_YELLOW }, { "Lights", 0, 1, 1 }, { "Duo", 0, 2, AC_DUO_OFF },
};

const ac_param_t *ac_param_info(int i) { return (i >= 0 && i < P_NPARAMS) ? &PARAMS[i] : &PARAMS[0]; }

static void cpy(char *d, const char *s)
{
    int i = 0;
    while (s[i] && i < 15) {
        d[i] = s[i];
        i++;
    }
    d[i] = 0;
}

static char *itoa_s(int v, char *b)
{
    char t[12];
    int n = 0, i = 0;
    unsigned u = v < 0 ? (unsigned)-v : (unsigned)v;
    if (v < 0)
        b[i++] = '-';
    do {
        t[n++] = (char)('0' + u % 10u);
        u /= 10u;
    } while (u);
    while (n)
        b[i++] = t[--n];
    b[i] = 0;
    return b + i;
}

static void with_unit(char *b, int v, const char *unit, int plus)
{
    char *e;
    if (plus && v > 0)
        *b++ = '+';
    e = itoa_s(v, b);
    cpy(e, unit);
}

static void pan_text(char *b, int v)
{
    if (v == 0) {
        cpy(b, "C");
        return;
    }
    b[0] = v < 0 ? 'L' : 'R';
    itoa_s(v < 0 ? -v : v, b + 1);
}

void ac_param_text(int i, int v, char *b)
{
    static const char *const DLY[9] = { "", "1/16", "1/8", "3/16", "1/4", "5/16", "3/8", "7/16", "1/2" };
    static const char *const MIDI[4] = { "Off", "Notes", "Clock", "Both" };
    b[0] = 0;
    if (i >= P_DRUM && i < P_B_CUT) {
        int t = (i - P_DRUM) / AC_NDK, k = (i - P_DRUM) % AC_NDK;
        if (k == DK_MODEL)
            cpy(b, DR_MODEL_NAME[t][(unsigned)v < DR_NMODEL ? v : 0]);
        else if (k == DK_PAN)
            pan_text(b, v);
        else if (k == DK_TUNE)
            with_unit(b, v, "", 1);
        else
            itoa_s(v, b);
        return;
    }
    switch (i) {
    case P_TEMPO: with_unit(b, v, " BPM", 0); break;
    case P_ROOT: cpy(b, AC_NOTE_NAME[(unsigned)v % 12u]); break;
    case P_DLY_T: cpy(b, DLY[v >= 1 && v <= 8 ? v : 3]); break;
    case P_DJ:
        if (v == 0) {
            cpy(b, "Off");
        } else {
            cpy(b, v < 0 ? "LP " : "HP ");
            itoa_s(v < 0 ? -v : v, b + 3);
        }
        break;
    case P_B_WAVE: cpy(b, v ? "Square" : "Saw"); break;
    case P_B_TUNE: with_unit(b, v, " st", 1); break;
    case P_B_SLIDE: with_unit(b, v, " ms", 0); break;
    case P_B_PAN: pan_text(b, v); break;
    case P_TUNE: with_unit(b, v, " ct", 1); break;
    case P_SYNC: cpy(b, v ? "Clock" : "Free"); break;
    case P_MIDI: cpy(b, MIDI[v & 3]); break;
    case P_MCH: itoa_s(v + 1, b); break;
    case P_THEME: cpy(b, AC_THEME_NAME[(unsigned)v < AC_NTHEMES ? v : 0]); break;
    case P_LEDS: cpy(b, v ? "On" : "Off"); break;
    case P_DUO: cpy(b, v == AC_DUO_LEAD ? "Lead" : v == AC_DUO_FOLLOW ? "Follow" : "Off"); break;
    default: itoa_s(v, b); break;
    }
}

/* ------------------------------------------------------------ the knob banks --- */
static const int8_t BANK_BASS[3][4] = {
    { P_B_CUT, P_B_RES, P_B_ENV, P_B_DEC }, { P_B_ACC, P_B_DRV, P_B_TUNE, P_B_SLIDE },
    { P_B_WAVE, P_B_LVL, P_B_DLY, P_B_VERB },
};
static const int8_t BANK_MASTER[3][4] = {
    { P_ACCENT, P_SIDE, P_DRIVE, P_DJ }, { P_DLY_T, P_DLY_FB, P_DLY_TONE, P_VERB }, { P_TEMPO, P_ROOT, P_B_PAN, P_B_TONE },
};
static const char *const NAME_DRUM[2] = { "Sound", "Model / Sends" };
static const char *const NAME_BASS[3] = { "Filter", "Accent / Drive", "Osc / Sends" };
static const char *const NAME_MASTER[3] = { "Master", "Delay / Reverb", "Tempo / Key" };

int ac_banks(int t) { return t < RS_NDRUM ? 2 : 3; }

const char *ac_bank_name(int t, int bank)
{
    if (bank < 0 || bank >= ac_banks(t))
        return "";
    return t < RS_NDRUM ? NAME_DRUM[bank] : t == RS_BASS ? NAME_BASS[bank] : NAME_MASTER[bank];
}

int ac_bank_param(int t, int bank, int k)
{
    if (t < 0 || t >= RS_NTRACK || bank < 0 || bank >= ac_banks(t) || k < 0 || k > 3)
        return -1;
    if (t < RS_NDRUM)
        return P_D(t, bank * 4 + k);
    return t == RS_BASS ? BANK_BASS[bank][k] : BANK_MASTER[bank][k];
}

/* ------------------------------------------------------------ commands --- */
enum { C_SET, C_RELOAD, C_PLAY, C_STOP, C_HIT, C_KEY_ON, C_KEY_OFF, C_PICK, C_CHAIN, C_MUTE, C_FILL, C_LOOP,
       C_PANIC, C_REMOTE, C_CLOCK, C_DUO, C_HEAT };
#define QN 256u
static uint32_t q[QN];
static volatile uint32_t q_w, q_r;
static void post(uint32_t c, int a, int b)
{
    uint32_t w = q_w;
    if (w - q_r >= QN)
        return;                        /* full: dropped (never, at the UI's rate) */
    q[w % QN] = c << 24 | ((uint32_t)a & 0xFFu) << 16 | ((uint32_t)b & 0xFFFFu);
    BARRIER();
    q_w = w + 1;
}
void ac_set_param(int p, int v) { post(C_SET, p, v); }
void ac_reload(void) { post(C_RELOAD, 0, 0); }
void ac_play(void) { post(C_PLAY, 0, 0); }
void ac_stop(void) { post(C_STOP, 0, 0); }
void ac_hit(int t, int vel) { post(C_HIT, t, vel); }
void ac_key(int note, int on) { post(on ? C_KEY_ON : C_KEY_OFF, 0, note); }
void ac_pick(int pat, int now) { post(C_PICK, pat, now); }
void ac_chain(int on) { post(C_CHAIN, on, 0); }
void ac_mute(int t, int on) { post(C_MUTE, t, on); }
void ac_fill(int on) { post(C_FILL, on, 0); }
void ac_loop(int from, int len) { post(C_LOOP, from, len); }
void ac_panic(void) { post(C_PANIC, 0, 0); }
void ac_remote(int on) { post(C_REMOTE, on, 0); }
void ac_clock(int msg) { post(C_CLOCK, msg, 0); }
void ac_duo(int cc, int v) { post(C_DUO, cc, v); }
void ac_heat(int h) { post(C_HEAT, h, 0); }

/* -------------------------------------------------------------- state --- */
ac_set_t ac_set AC_POOL;
rs_t ac_rs;
volatile uint8_t ac_playing, ac_ext;
volatile float ac_bpm = 124.0f;
volatile float ac_level[RS_NTRACK], ac_glow[RS_NTRACK];
volatile uint8_t ac_note;
volatile uint32_t ac_notes, ac_ticks;

static int16_t par[P_NPARAMS];
static acid_t bass;
static dr_t drums;
static float b_send_d, b_send_r, b_pan_l = 0.7071f, b_pan_r = 0.7071f, side_k, acc_k = 0.6f;
static float tune_dev;                 /* the device's tune, semitones */
static uint8_t remote;
static float remote_g = 1.0f;
static float peak_b, peak_m;

float ac_cutoff_hz(void) { return acid_cutoff_hz(&bass); }

static float pct(int v) { return (float)v * 0.01f; }

/* ------------------------------------------------------------ the echo --- */
/* ping-pong (BIT-1's): one line at half the rate, the input at its start, the left tap at T and the right at 2T,
 * the right fed back into the start through a low pass (Tone). Up to a second a side. */
#define ECHO_N 44100
static int16_t echo_buf[ECHO_N] AC_POOL;
static int echo_w, echo_odd;
static float echo_d = 8000.0f, echo_d_t = 8000.0f, echo_fb, echo_lp, echo_hp, echo_in, echo_lpk = 0.3f;
static float echo_yl, echo_yr, echo_ol, echo_or;
static inline float echo_tap(float d)
{
    float rp = (float)echo_w - d, y0, y1, f;
    int i0;
    if (rp < 0.0f)
        rp += (float)ECHO_N;
    i0 = (int)rp;
    f = rp - (float)i0;
    y0 = (float)echo_buf[i0] * (1.0f / 32768.0f);
    y1 = (float)echo_buf[i0 + 1 < ECHO_N ? i0 + 1 : 0] * (1.0f / 32768.0f);
    return y0 + (y1 - y0) * f;
}
static inline void echo_step(float in, float *l, float *r)
{
    if (echo_odd ^= 1) {               /* every other sample: one in, two out */
        float w;
        echo_d += (echo_d_t - echo_d) * 0.0005f;
        echo_yl = echo_tap(echo_d);
        echo_yr = echo_tap(2.0f * echo_d);
        echo_lp += echo_lpk * (echo_yr - echo_lp);
        echo_hp += 0.004f * (echo_lp - echo_hp);
        w = fm_clampf((echo_in + in) * 0.5f + echo_fb * (echo_lp - echo_hp), -0.999f, 0.999f);
        echo_buf[echo_w] = (int16_t)(w * 32767.0f);
        if (++echo_w >= ECHO_N)
            echo_w = 0;
    } else {
        echo_in = in;
    }
    echo_ol += 0.5f * (echo_yl - echo_ol);
    echo_or += 0.5f * (echo_yr - echo_or);
    *l = echo_ol;
    *r = echo_or;
}
static void echo_time(void)
{
    float d = (float)par[P_DLY_T] * 0.25f * 60.0f / fm_maxf(ac_bpm, 30.0f) * (AC_SR * 0.5f);
    echo_d_t = fm_clampf(d, 200.0f, (float)(ECHO_N / 2 - 4));
}

/* ------------------------------------------------- reverb: Dattorro's plate --- */
/* J. Dattorro, "Effect Design, Part 1", JAES 1997 (as in AMB-1, after FoMni) */
#define DS(n) (((n) * 14818 + 5000) / 10000)          /* 44100 / 29761 */
#define PRE_N 1323                                   /* 30 ms */
#define EXC DS(16)
#define EXC_MAX (2 * EXC)
enum { L_PRE, L_IN1, L_IN2, L_IN3, L_IN4, L_APL, L_D1L, L_AP2L, L_D2L, L_APR, L_D1R, L_AP2R, L_D2R, L_N };
static const int DL_LEN[L_N] = { PRE_N, DS(142), DS(107), DS(379), DS(277), DS(672) + EXC_MAX + 2, DS(4453), DS(1800),
                                 DS(3720), DS(908) + EXC_MAX + 2, DS(4217), DS(2656), DS(3163) };
#define DL_TOTAL (PRE_N + DS(142) + DS(107) + DS(379) + DS(277) + DS(672) + DS(4453) + DS(1800) + DS(3720) + DS(908) + \
                  DS(4217) + DS(2656) + DS(3163) + 2 * (EXC_MAX + 2))
static float pl_buf[DL_TOTAL] AC_POOL;
typedef struct {
    float *b;
    int n, i;
} dl_t;
static dl_t dl[L_N];
static float pl_bw, pl_damp_l, pl_damp_r, pl_decay = 0.7f, pl_decay_t = 0.7f, lfo_s, lfo_c = 1.0f;

static inline float tap(const dl_t *d, int k)
{
    int j = d->i - k;
    return d->b[j < 0 ? j + d->n : j];
}
static inline void push(dl_t *d, float x)
{
    d->b[d->i] = x;
    if (++d->i >= d->n)
        d->i = 0;
}
static inline float allpass(dl_t *d, int len, float x, float g)
{
    float z = tap(d, len), v = x - g * z;
    push(d, fm_flush(v));
    return z + g * v;
}
static inline float allpass_mod(dl_t *d, float len, float x, float g)
{
    int k = (int)len;
    float f = len - (float)k, z = tap(d, k) + (tap(d, k + 1) - tap(d, k)) * f, v = x - g * z;
    push(d, fm_flush(v));
    return z + g * v;
}
static inline void reverb(float in, float *ol, float *or_)
{
    float x, a, b, fb_l = tap(&dl[L_D2R], DS(3163)), fb_r = tap(&dl[L_D2L], DS(3720));
    push(&dl[L_PRE], in);
    x = tap(&dl[L_PRE], PRE_N);
    pl_bw += 0.6f * (x - pl_bw);
    x = allpass(&dl[L_IN1], DS(142), pl_bw, 0.75f);
    x = allpass(&dl[L_IN2], DS(107), x, 0.75f);
    x = allpass(&dl[L_IN3], DS(379), x, 0.625f);
    x = allpass(&dl[L_IN4], DS(277), x, 0.625f);
    {
        float s = lfo_s + 0.0001f * lfo_c, c = lfo_c - 0.0001f * s;
        lfo_s = s;
        lfo_c = c;
    }
    a = allpass_mod(&dl[L_APL], (float)DS(672) + (float)EXC * lfo_s, x + pl_decay * fb_l, -0.7f);
    push(&dl[L_D1L], a);
    b = tap(&dl[L_D1L], DS(4453));
    pl_damp_l += 0.4f * (b - pl_damp_l);
    b = allpass(&dl[L_AP2L], DS(1800), pl_damp_l * pl_decay, 0.5f);
    push(&dl[L_D2L], b);
    a = allpass_mod(&dl[L_APR], (float)DS(908) + (float)EXC * lfo_c, x + pl_decay * fb_r, -0.7f);
    push(&dl[L_D1R], a);
    b = tap(&dl[L_D1R], DS(4217));
    pl_damp_r += 0.4f * (b - pl_damp_r);
    b = allpass(&dl[L_AP2R], DS(2656), pl_damp_r * pl_decay, 0.5f);
    push(&dl[L_D2R], b);
    *ol = 0.6f * (tap(&dl[L_D1R], DS(266)) + tap(&dl[L_D1R], DS(2974)) - tap(&dl[L_AP2R], DS(1913)) +
                  tap(&dl[L_D2R], DS(1996)) - tap(&dl[L_D1L], DS(1990)) - tap(&dl[L_AP2L], DS(187)) -
                  tap(&dl[L_D2L], DS(1066)));
    *or_ = 0.6f * (tap(&dl[L_D1L], DS(353)) + tap(&dl[L_D1L], DS(3627)) - tap(&dl[L_AP2L], DS(1228)) +
                   tap(&dl[L_D2L], DS(2673)) - tap(&dl[L_D1R], DS(2111)) - tap(&dl[L_AP2R], DS(335)) -
                   tap(&dl[L_D2R], DS(121)));
}
static void plate_init(void)
{
    float *p = pl_buf;
    int k, i;
    for (k = 0; k < L_N; k++) {
        dl[k].b = p;
        dl[k].n = DL_LEN[k];
        dl[k].i = 0;
        p += DL_LEN[k];
    }
    for (i = 0; i < DL_TOTAL; i++)
        pl_buf[i] = 0.0f;
    pl_bw = pl_damp_l = pl_damp_r = 0.0f;
    lfo_s = 0.0f;
    lfo_c = 1.0f;
}

/* -------------------------------------------------------- the master --- */
static float drive_g = 1.0f, drive_n = 1.0f;
static vx_svf_t dj_l, dj_r;            /* the DJ filter: its low-pass, and the high-pass from it */
static int dj_mode;                    /* 0 off, -1 low-pass, 1 high-pass */
static float dj_fc_t = 1000.0f, dj_fc = 1000.0f;

static void dj_set(int v)
{
    dj_mode = v < 0 ? -1 : v > 0 ? 1 : 0;
    if (v < 0)
        dj_fc_t = 18000.0f * fm_exp2f((float)v * 0.075f);         /* -100: about 100 Hz */
    else if (v > 0)
        dj_fc_t = 20.0f * fm_exp2f((float)v * 0.075f);            /* 100: about 3.6 kHz */
}

/* the bass's filter: the Filter page's Cutoff and Resonance, opened further by the game's heat */
static float heat;
volatile uint8_t ac_duo_peer, ac_duo_root, ac_duo_section, ac_duo_fill;
volatile uint32_t ac_duo_heard, ac_duo_sections, ac_duo_fills;
static void bass_filter(void)
{
    float c = pct(par[P_B_CUT]) + heat * 0.32f, r = pct(par[P_B_RES]) + heat * 0.22f;
    bass.cutoff = c > 1.0f ? 1.0f : c;
    bass.reso = r > 0.96f ? 0.96f : r;
}

/* ------------------------------------------------------------ MIDI --- */
static const uint8_t DRUM_NOTE[RS_NDRUM] = { 36, 38, 42, 46, 39, 45 };
static const uint8_t PERC_NOTE[DR_NMODEL] = { 45, 37, 56 };
static int drum_note(int t) { return t == DR_PC ? PERC_NOTE[drums.l[DR_PC].model % DR_NMODEL] : DRUM_NOTE[t]; }
static int midi_notes_on(void)
{
    return !remote && par[P_DUO] != AC_DUO_LEAD && (par[P_MIDI] == AC_MIDI_NOTES || par[P_MIDI] == AC_MIDI_BOTH);
}
static void midi_bass(int on, int n, int vel)
{
    if (midi_notes_on())
        ac_midi_out((on ? 0x90u : 0x80u) | (uint32_t)(par[P_MCH] & 15), (uint32_t)n & 127u, on ? (uint32_t)vel : 0u);
}
static void midi_drum(int t, int vel)
{
    if (midi_notes_on()) {             /* channel 10, a short note */
        ac_midi_out(0x99u, (uint32_t)drum_note(t), (uint32_t)vel);
        ac_midi_out(0x89u, (uint32_t)drum_note(t), 0u);
    }
}
static void midi_rt(uint32_t st)
{
    if (!remote && (par[P_MIDI] == AC_MIDI_CLOCK || par[P_MIDI] == AC_MIDI_BOTH || par[P_DUO] == AC_DUO_LEAD))
        ac_midi_out(st, 0, 0);
}

/* ------------------------------------------------- who plays --- */
static int seq_note = -1;              /* the bass's sequenced note (-1 none) */
#define NKEY 8
static int keys[NKEY], nkeys;          /* the bass's keys held */

static void drum_hit(int t, int vel)
{
    float v = (float)vel * (1.0f / 127.0f);
    if (vel >= 127)
        v = 0.75f + 0.25f * acc_k + acc_k * 0.35f;      /* accented: louder by the Accent knob */
    else
        v *= 0.78f;
    dr_hit(&drums, t, fm_minf(v, 1.0f));
    ac_glow[t] = 1.0f;
    ac_notes++;
    midi_drum(t, vel);
}

static void bass_on(int note, int acc, int legato)
{
    acid_note(&bass, note, acc, legato);
    ac_glow[RS_BASS] = 1.0f;
    ac_note = (uint8_t)note;
    ac_notes++;
}

static void seq_out(void *ctx, int type, int t, int note, int vel, int slide)
{
    (void)ctx;
    if (type == RS_HIT) {
        drum_hit(t, vel);
        if (vel >= 127)
            ac_glow[RS_ACC] = 1.0f;
    } else if (type == RS_ON) {
        int was = seq_note;
        bass_on(note, vel >= 127, slide);
        midi_bass(1, note, vel);       /* on before off: a slide is legato on a synth that follows */
        if (was >= 0 && was != note)
            midi_bass(0, was, 0);
        seq_note = note;
    } else {
        if (!nkeys)
            acid_gate_off(&bass);
        if (seq_note >= 0)
            midi_bass(0, seq_note, 0);
        seq_note = -1;
    }
}

static void key_on(int note)
{
    int i, j;
    if (note < 0 || note > 127)
        return;
    for (i = 0; i < nkeys; i++)
        if (keys[i] == note) {
            for (j = i; j < nkeys - 1; j++)
                keys[j] = keys[j + 1];
            nkeys--;
            break;
        }
    if (nkeys >= NKEY) {
        for (j = 0; j < NKEY - 1; j++)
            keys[j] = keys[j + 1];
        nkeys--;
    }
    bass_on(note, 0, nkeys > 0);
    keys[nkeys++] = note;
    midi_bass(1, note, 100);
}

static void key_off(int note)
{
    int i, j;
    for (i = 0; i < nkeys; i++)
        if (keys[i] == note)
            break;
    if (i == nkeys)
        return;
    for (j = i; j < nkeys - 1; j++)
        keys[j] = keys[j + 1];
    nkeys--;
    midi_bass(0, note, 0);
    if (i == nkeys && nkeys > 0)
        acid_note(&bass, keys[nkeys - 1], 0, 1);   /* back to the key under it */
    else if (!nkeys && seq_note < 0)
        acid_gate_off(&bass);
}

static void all_quiet(void)
{
    rs_stop(&ac_rs);
    acid_gate_off(&bass);
    nkeys = 0;
    seq_note = -1;
    if (!remote && par[P_MIDI] != AC_MIDI_OFF) {
        ac_midi_out(0xB0u | (uint32_t)(par[P_MCH] & 15), 123u, 0u);   /* all notes off */
        ac_midi_out(0xB9u, 123u, 0u);
    }
}

/* ------------------------------------------------------------ apply --- */
static void tune_all(void)
{
    int t;
    bass.tune = ((float)par[P_B_TUNE] + tune_dev) * (1.0f / 12.0f);
    for (t = 0; t < RS_NDRUM; t++)
        drums.l[t].tune = ((float)par[P_D(t, DK_TUNE)] + tune_dev) * (1.0f / 50.0f);
}

static void pan(int v, float *l, float *r)
{
    float p = (float)v * 0.01f;        /* -0.5..0.5 */
    *l = fm_sqrtf(0.5f - p);           /* equal power: 0.71 each in the middle */
    *r = fm_sqrtf(0.5f + p);
}

static void apply(int p, int v)
{
    const ac_param_t *pi = ac_param_info(p);
    if (v < pi->lo)
        v = pi->lo;
    if (v > pi->hi)
        v = pi->hi;
    par[p] = (int16_t)v;
    if (p < P_NSET)
        ac_set.par[p] = (int16_t)v;
    if (p >= P_DRUM && p < P_B_CUT) {
        int t = (p - P_DRUM) / AC_NDK, k = (p - P_DRUM) % AC_NDK;
        dr_lane_t *L = &drums.l[t];
        switch (k) {
        case DK_TUNE: tune_all(); break;
        case DK_DECAY: L->decay = pct(v); break;
        case DK_TONE: L->tone = pct(v); break;
        case DK_LEVEL: L->level = pct(v); break;
        case DK_MODEL: L->model = v; break;
        case DK_DELAY: L->send_d = pct(v) * pct(v); break;
        case DK_VERB: L->send_r = pct(v) * pct(v); break;
        default: pan(v, &L->pan_l, &L->pan_r); break;
        }
        return;
    }
    switch (p) {
    case P_TEMPO: if (!ac_ext) { ac_bpm = (float)v; echo_time(); } break;
    case P_ACCENT: acc_k = pct(v); break;
    case P_SIDE: side_k = pct(v) * 0.85f; break;
    case P_DLY_T: echo_time(); break;
    case P_DLY_FB: echo_fb = pct(v) * 1.05f; break;
    case P_DLY_TONE: echo_lpk = 0.08f + pct(v) * 0.8f; break;
    case P_VERB: pl_decay_t = 0.4f + pct(v) * 0.52f; break;
    case P_DRIVE:
        drive_g = 1.0f + pct(v) * 6.0f;
        drive_n = 1.0f / (1.0f + pct(v) * 2.0f);
        break;
    case P_DJ: dj_set(v); break;
    case P_B_CUT: case P_B_RES: bass_filter(); break;
    case P_B_ENV: bass.envmod = pct(v); break;
    case P_B_DEC: bass.decay = pct(v); break;
    case P_B_ACC: bass.accent = pct(v); break;
    case P_B_DRV: bass.drive = pct(v); break;
    case P_B_TONE: bass.tone = pct(v); break;
    case P_B_LVL: bass.level = pct(v); break;
    case P_B_WAVE: bass.wave = v ? ACID_SQUARE : ACID_SAW; break;
    case P_B_TUNE: tune_all(); break;
    case P_B_SLIDE: bass.slide_ms = (float)v; break;
    case P_B_DLY: b_send_d = pct(v) * pct(v); break;
    case P_B_VERB: b_send_r = pct(v) * pct(v); break;
    case P_B_PAN: pan(v, &b_pan_l, &b_pan_r); break;
    case P_TUNE: tune_dev = (float)v * 0.01f; tune_all(); break;
    default: break;
    }
}

/* ------------------------------------------------------------ the clock --- */
static float tick_pos;                 /* samples to the next tick */
static float tick_gap;                 /* the clock in's samples between its ticks (smoothed) */
static uint32_t since_tick, ext_age;
static int ext_pending;                /* sequencer ticks owed to the clock in */
static int clk_div;                    /* our clock out: one every 4 ticks */

static float samples_a_tick(void)
{
    if (ac_ext && tick_gap > 0.0f)
        return tick_gap * 0.25f;       /* four of ours to each of the clock's */
    return AC_SR * 60.0f / (fm_maxf(ac_bpm, 20.0f) * (float)RS_PPQN);
}

static void tick(void)
{
    rs_tick(&ac_rs);
    ac_ticks++;
    if (!ac_ext && ++clk_div >= RS_PPQN / 24) {
        clk_div = 0;
        midi_rt(0xF8u);
    }
}

static void play_start(void)
{
    all_quiet();
    rs_start(&ac_rs);
    ac_playing = 1;
    tick_pos = 0.0f;
    clk_div = 0;
    ext_pending = 0;
    if (!ac_ext) {
        midi_rt(0xFAu);
        midi_rt(0xF8u);
    }
}

static void play_stop(void)
{
    all_quiet();
    ac_playing = 0;
    if (!ac_ext)
        midi_rt(0xFCu);
}

static void reload(void)
{
    int p, m[RS_NTRACK], ch = ac_rs.chain_on;
    for (p = 0; p < RS_NTRACK; p++)
        m[p] = ac_rs.mute[p];
    all_quiet();
    ac_playing = 0;
    for (p = 0; p < P_NSET; p++)
        apply(p, ac_set.par[p]);
    rs_init(&ac_rs, &ac_set.seq, seq_out, 0);
    for (p = 0; p < RS_NTRACK; p++)
        ac_rs.mute[p] = (uint8_t)m[p];
    if (ch)
        rs_chain(&ac_rs, 1);
}

/* ------------------------------------------------------------ drain --- */
static void drain(void)
{
    while (q_r != q_w) {
        uint32_t c = q[q_r % QN];
        int a = (int)(c >> 16 & 0xFFu), b = (int)(int16_t)(c & 0xFFFFu);
        BARRIER();
        q_r++;
        switch (c >> 24) {
        case C_SET:
            if (a < P_NPARAMS)
                apply(a, b);
            break;
        case C_RELOAD: reload(); break;
        case C_PLAY: play_start(); break;
        case C_STOP: play_stop(); break;
        case C_HIT:
            if (a < RS_NDRUM)
                drum_hit(a, b < 1 ? 1 : b > 127 ? 127 : b);
            break;
        case C_KEY_ON: key_on(b); break;
        case C_KEY_OFF: key_off(b); break;
        case C_PICK: rs_pick(&ac_rs, a, b); break;
        case C_CHAIN: rs_chain(&ac_rs, a); break;
        case C_MUTE: rs_mute(&ac_rs, a, b); break;
        case C_FILL: rs_fill(&ac_rs, a); break;
        case C_LOOP: rs_loop(&ac_rs, a, b); break;
        case C_PANIC:
            all_quiet();
            dr_kill(&drums);
            ac_playing = 0;
            break;
        case C_REMOTE:
            remote = (uint8_t)(a != 0);
            if (remote)
                all_quiet(), ac_playing = 0;
            break;
        case C_DUO:
            if (!remote && par[P_DUO] == AC_DUO_LEAD)
                ac_midi_out(0xB0u | AC_DUO_CH, (uint32_t)a & 127u, (uint32_t)b & 127u);
            break;
        case C_HEAT:
            heat = (float)(a < 0 ? 0 : a > 100 ? 100 : a) * 0.01f;
            bass_filter();
            break;
        case C_CLOCK:
            if ((!par[P_SYNC] && par[P_DUO] != AC_DUO_FOLLOW) || par[P_DUO] == AC_DUO_LEAD)
                break;                         /* the lead keeps its own time */
            ext_age = 0;
            if (a == AC_CLK_TICK) {
                if (since_tick > 0u && since_tick < (uint32_t)AC_SR) {
                    tick_gap = tick_gap > 0.0f ? tick_gap + ((float)since_tick - tick_gap) * 0.05f
                                               : (float)since_tick;
                    ac_bpm = AC_SR * 60.0f / (24.0f * tick_gap);
                    echo_time();
                }
                since_tick = 0;
                ac_ext = 1;
                if (ac_playing) {
                    while (ext_pending > 0) {  /* behind: catch up now */
                        tick();
                        ext_pending--;
                    }
                    tick();                    /* the clock's own tick, now; three more spread over the gap */
                    ext_pending = RS_PPQN / 24 - 1;
                    tick_pos = samples_a_tick();
                }
            } else if (a == AC_CLK_START) {
                ac_ext = 1;
                play_start();
                ext_pending = 0;
                tick_pos = 1e9f;               /* the first tick comes with the clock */
            } else if (a == AC_CLK_CONTINUE) {
                ac_ext = 1;
                ac_playing = 1;
            } else {
                play_stop();
            }
            break;
        default: break;
        }
    }
}

void ac_midi_in(uint32_t st, uint32_t d1, uint32_t d2)
{
    uint32_t type = st & 0xF0u, ch = st & 15u;
    if (st == 0xF8u)
        ac_clock(AC_CLK_TICK);
    else if (st == 0xFAu)
        ac_clock(AC_CLK_START);
    else if (st == 0xFBu)
        ac_clock(AC_CLK_CONTINUE);
    else if (st == 0xFCu)
        ac_clock(AC_CLK_STOP);
    else if (ch == AC_DUO_CH && type == 0xB0u) {
        if (d1 == AC_CC_HELLO)                   /* kept whatever Duo says: the screen acts on them as the follow */
            ac_duo_peer = (uint8_t)d2, ac_duo_heard++;
        else if (d1 == AC_CC_ROOT)
            ac_duo_root = (uint8_t)(d2 % 12u), ac_duo_heard++;
        else if (d1 == AC_CC_SECTION)
            ac_duo_section = (uint8_t)d2, ac_duo_sections++;
        else if (d1 == AC_CC_FILL)
            ac_duo_fill = d2 >= 64u, ac_duo_fills++;
    } else if (ch == 9u && type == 0x90u && d2 > 0u) {
        int t;
        for (t = 0; t < RS_NDRUM; t++)
            if ((uint32_t)DRUM_NOTE[t] == d1 || (t == DR_PC && (d1 == 37u || d1 == 56u)))
                ac_hit(t, (int)d2);
    } else if (ch == (uint32_t)(par[P_MCH] & 15) && ch != 9u && (type == 0x90u || type == 0x80u))
        ac_key((int)(d1 & 127u), type == 0x90u && d2 > 0u);
}

/* --------------------------------------------------------------- render --- */
#define BLK 64
static void render_chunk(int32_t *out, uint32_t n, float gain)
{
    float b[BLK], dl[BLK], dr[BLK], dsd[BLK], dsr[BLK];
    uint32_t j;
    int t;
    float duck0 = drums.duck, duck1;
    for (j = 0; j < n; j++)
        b[j] = dl[j] = dr[j] = dsd[j] = dsr[j] = 0.0f;
    acid_render(&bass, b, (int)n);
    dr_render(&drums, (int)n, dl, dr, dsd, dsr);
    duck1 = drums.duck;
    dj_fc += (dj_fc_t - dj_fc) * 0.2f;
    if (dj_mode) {
        vx_svf_set(&dj_l, dj_fc, 0.35f, AC_SR);
        dj_r.a1 = dj_l.a1, dj_r.a2 = dj_l.a2, dj_r.a3 = dj_l.a3;
    }
    for (j = 0; j < n; j++) {
        float el, er, wl, wr, ol, or_, ds, rs;
        float duck = 1.0f - side_k * (duck0 + (duck1 - duck0) * (float)j / (float)n);
        ds = b[j] * b_send_d + dsd[j];
        rs = b[j] * b_send_r + dsr[j];
        echo_step(ds, &el, &er);
        reverb((rs + (el + er) * 0.2f) * 0.55f, &wl, &wr);
        ol = dl[j] + (b[j] * b_pan_l + el + wl * 1.2f) * duck;
        or_ = dr[j] + (b[j] * b_pan_r + er + wr * 1.2f) * duck;
        if (dj_mode) {
            float lpl = vx_svf_lp(&dj_l, ol), lpr = vx_svf_lp(&dj_r, or_);
            if (dj_mode < 0)
                ol = lpl, or_ = lpr;
            else
                ol -= lpl, or_ -= lpr;
        }
        if (drive_g > 1.001f) {
            ol = vx_soft(ol * drive_g) * drive_n * 1.4f;
            or_ = vx_soft(or_ * drive_g) * drive_n * 1.4f;
        }
        remote_g += ((remote ? 0.0f : 1.0f) - remote_g) * 0.002f;
        ol *= 1.1f * gain * remote_g;
        or_ *= 1.1f * gain * remote_g;
        out[2 * j] = (int32_t)(fm_tanhf(ol) * 8300000.0f);
        out[2 * j + 1] = (int32_t)(fm_tanhf(or_) * 8300000.0f);
        if (fm_fabsf(b[j]) > peak_b)
            peak_b = fm_fabsf(b[j]);
        if (fm_fabsf(ol) > peak_m)
            peak_m = fm_fabsf(ol);
    }
    vx_svf_flush(&dj_l);
    vx_svf_flush(&dj_r);
    {
        float k = fm_minf((float)n * (6.0f / AC_SR), 1.0f), gk = fm_minf((float)n * (5.0f / AC_SR), 1.0f);
        for (t = 0; t < RS_NTRACK; t++) {
            float lv = t < RS_NDRUM ? drums.l[t].amp * (drums.l[t].on ? 1.0f : 0.0f) : t == RS_BASS ? peak_b * 2.0f
                                                                                                 : peak_m;
            ac_level[t] = fm_maxf(fm_minf(lv, 1.0f), ac_level[t] * (1.0f - k));
            ac_glow[t] *= 1.0f - gk;
        }
        peak_b = peak_m = 0.0f;
    }
    pl_decay += (pl_decay_t - pl_decay) * fm_minf((float)n * (2.0f / AC_SR), 1.0f);
}

void ac_render(int32_t *out, uint32_t n, uint32_t gain_q12)
{
    const float gain = (float)gain_q12 * (1.0f / 4096.0f) * 2.0f;
    drain();
    if (ac_ext && ++ext_age > 100u) {  /* the clock stopped coming (~0.6 s): our own time */
        ac_ext = 0;
        ac_bpm = (float)par[P_TEMPO];
        echo_time();
    }
    since_tick += n;
    while (n) {
        uint32_t k = n > BLK ? BLK : n;
        int running = ac_playing && (!ac_ext || ext_pending > 0);
        if (running && tick_pos < (float)k)
            k = tick_pos < 1.0f ? 1u : (uint32_t)tick_pos;   /* to the next tick, so its notes land on time */
        render_chunk(out, k, gain);
        out += 2 * k;
        n -= k;
        if (running) {
            tick_pos -= (float)k;
            while (tick_pos <= 0.5f && (!ac_ext || ext_pending > 0)) {
                tick();
                if (ac_ext)
                    ext_pending--;
                tick_pos += samples_a_tick();
            }
        }
    }
}

void ac_init(void)
{
    int i;
    plate_init();
    for (i = 0; i < ECHO_N; i++)
        echo_buf[i] = 0;
    echo_w = 0;
    q_r = q_w = 0;
    acid_init(&bass, AC_SR);
    dr_init(&drums, AC_SR);
    dj_l.ic1 = dj_l.ic2 = dj_r.ic1 = dj_r.ic2 = 0.0f;
    seq_note = -1;
    nkeys = 0;
    ac_set_recipe(0, &ac_set);
    for (i = 0; i < P_NPARAMS; i++)
        apply(i, i < P_NSET ? ac_set.par[i] : PARAMS[i].def);
    rs_init(&ac_rs, &ac_set.seq, seq_out, 0);
    pl_decay = pl_decay_t;
    echo_d = echo_d_t;
    ac_playing = 0;
    ac_ext = 0;
    tick_pos = 0.0f;
}

/* ------------------------------------------------------------ the sets --- */
int ac_set_valid(const ac_set_t *s)
{
    int i;
    if (s->magic != AC_SET_MAGIC || s->format != AC_SET_FORMAT)
        return 0;
    for (i = 0; i < P_NSET; i++)
        if (s->par[i] < PARAMS[i].lo || s->par[i] > PARAMS[i].hi)
            return 0;
    return rs_set_valid(&s->seq);
}

/* THE FACTORY SETS: five grooves, each four patterns (the groove; the groove with more; a breakdown, no kick;
 * the groove with a new bass line), a bass line rolled from a seed, and a chain through them (off until CHAIN).
 * A drum line is 16 steps: x a hit, r a hit of two sub-steps, ? a hit half the time, . nothing. */
typedef struct {
    const char *name;
    uint8_t tempo, root, shuffle, perc;            /* perc: its model */
    uint32_t seed;
    const char *d[RS_NDRUM], *acc;
    const char *more[RS_NDRUM];                    /* pattern 2's extra hits (pattern 1's plus these) */
    int8_t cut, res, env, dec, drv, wave;
} recipe_t;
static const recipe_t RECIPE[AC_NSET] = {
    { "Warehouse", 124, 9, 10, 1, 7,
      { "x...x...x...x...", "................", "..x...x...x...x.", "................", "....x.......x...",
        "...............?" }, "x...x...x...x...",
      { "", "............x..r", "x...x...x...x...", "", "", "......x......x.." }, 30, 65, 55, 35, 20, 0 },
    { "Phosphor", 132, 4, 0, 1, 23,
      { "x...x...x...x...", "....x.......x...", "xxxxxxxxxxxxxxxx", "..x...x...x...x.", "................",
        "...x..x....x..x." }, "x...x...x...x...",
      { "", "...............r", "", "", "....x.......x...", "" }, 25, 80, 70, 25, 40, 0 },
    { "Electro", 118, 2, 0, 2, 37,
      { "x.....x...x.....", "....x.......x...", "x.x.x.x.x.x.x.x.", "................", "............x...",
        "......x.......x." }, "x...........x...",
      { "...x............", "..............x.", "", "...x.......x....", "", "" }, 40, 55, 45, 50, 10, 1 },
    { "Breaks", 128, 7, 25, 0, 41,
      { "x.x.......x.....", "....x..x.x..x...", "x.x.x.x.x.x.x.x.", ".......x........", "................",
        "..............x." }, "x...x.......x...",
      { "", "...........?...r", "", "", "....x.......x...", "" }, 20, 70, 75, 30, 25, 0 },
    { "Acid Night", 136, 0, 5, 0, 59,
      { "x...x...x...x...", "................", "x.xxx.xxx.xxx.xx", "..x...x...x...x.", "....x.......x...",
        "..............x." }, "x.......x.......",
      { "", "............x.x.", "", "", "", "......x......x.." }, 32, 85, 65, 20, 55, 1 },
};

const char *ac_set_title(int i) { return RECIPE[(unsigned)i < AC_NSET ? i : 0].name; }

static void lines(rs_pat_t *p, const char *const d[RS_NDRUM], const char *acc)
{
    int t, s;
    for (t = 0; t < RS_NDRUM; t++)
        for (s = 0; s < 16 && d[t][s]; s++) {
            char c = d[t][s];
            if (c == '.')
                continue;
            p->on[t] |= 1u << s;
            if (c == 'r')
                rs_set_sub(p, t, s, 2);
            if (c == '?')
                rs_set_prob(p, t, s, 2);
        }
    for (s = 0; acc && s < 16 && acc[s]; s++)
        if (acc[s] == 'x')
            p->acc |= 1u << s;
}

void ac_set_recipe(int i, ac_set_t *s)
{
    const recipe_t *r = &RECIPE[(unsigned)i < AC_NSET ? i : 0];
    int p, k;
    uint8_t *raw = (uint8_t *)s;
    for (p = 0; p < (int)sizeof *s; p++)
        raw[p] = 0;
    s->magic = AC_SET_MAGIC;
    s->format = AC_SET_FORMAT;
    cpy(s->name, r->name);
    for (p = 0; p < P_NSET; p++)
        s->par[p] = PARAMS[p].def;
    s->par[P_TEMPO] = r->tempo;
    s->par[P_ROOT] = r->root;
    s->par[P_D(DR_PC, DK_MODEL)] = r->perc;
    s->par[P_B_CUT] = r->cut;
    s->par[P_B_RES] = r->res;
    s->par[P_B_ENV] = r->env;
    s->par[P_B_DEC] = r->dec;
    s->par[P_B_DRV] = r->drv;
    s->par[P_B_WAVE] = r->wave;
    if (i == 1)                        /* Phosphor: the punchy kit; Electro: the tight one */
        for (k = 0; k < 5; k++)
            s->par[P_D(k, DK_MODEL)] = DR_MODEL_PUNCH;
    if (i == 2)
        for (k = 0; k < 5; k++)
            s->par[P_D(k, DK_MODEL)] = DR_MODEL_TIGHT;
    rs_set_default(&s->seq);
    for (p = 0; p < 4; p++) {
        rs_pat_t *pt = &s->seq.pat[p];
        pt->shuffle = r->shuffle;
        lines(pt, r->d, r->acc);
        if (p == 1)
            lines(pt, r->more, 0);
        if (p == 2) {
            rs_clear(pt, DR_BD);
            rs_clear(pt, DR_SD);
        }
        rs_roll_bass(pt, r->root, r->seed * 4u + (p == 3 ? 1u : 0u));
    }
    {   /* the chain: 1 1 2 2 3 4 */
        static const uint8_t SONG[6] = { 0, 0, 1, 1, 2, 3 };
        for (k = 0; k < 6; k++)
            s->seq.chain[k] = SONG[k];
        s->seq.chain_n = 6;
    }
}

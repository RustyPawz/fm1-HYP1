/* SPDX-License-Identifier: GPL-3.0-only */
/* The instrument (acd.h): ACD-1, a live acid box. The plate reverb, the ping-pong echo and the command queue are
 * AMB-1's (Charles Vestal), by way of BIT-1; the voices and the sequencer are ACD-1's own (acid.c, lead.c,
 * pad.c, acdseq.c). */
#include "acd.h"
#include "acid.h"
#include "lead.h"
#include "pad.h"
#include "fastmath.h"

#ifdef EN_HOST
#define AC_POOL
#else
#define AC_POOL __attribute__((section(".pool")))
#endif
#define BARRIER() __asm__ volatile("" ::: "memory")

const char *const AC_VOICE_NAME[SQ_NVOICE] = { "Bass", "Lead", "Pad" };
const char *const AC_THEME_NAME[AC_NTHEMES] = { "Yellow", "Green", "Purple", "Blue", "Red" };
const char *const AC_NOTE_NAME[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };

/* ------------------------------------------------------------ parameters --- */
#define VOX(d, r, p, k) { "Delay", 0, 100, d }, { "Reverb", 0, 100, r }, { "Pan", -50, 50, p }, { "Keys", 0, 1, k }
static const ac_param_t PARAMS[P_NPARAMS] = {
    { "Tempo", 40, 240, 126 }, { "Swing", 0, 100, 0 }, { "Root", 0, 11, 9 }, { "Scale", 0, SQ_NSCALE - 1, 0 },
    { "Time", 1, 8, 3 }, { "Feedback", 0, 95, 35 }, { "Tone", 0, 100, 50 }, { "Size", 0, 100, 55 },
    { "Drive", 0, 100, 0 }, { "Filter", -100, 100, 0 },
    /* the bass */
    { "Cutoff", 0, 100, 35 }, { "Reso", 0, 100, 60 }, { "Env Mod", 0, 100, 50 }, { "Decay", 0, 100, 30 },
    { "Accent", 0, 100, 60 }, { "Drive", 0, 100, 0 }, { "Tone", 0, 100, 100 }, { "Level", 0, 100, 80 },
    { "Wave", 0, 1, 0 }, { "Tune", -12, 12, 0 }, { "Slide", 20, 200, 60 },
    /* the lead */
    { "Wave A", 0, VX_NWAVE - 1, 0 }, { "Wave B", 0, LB_NWAVE - 1, 1 }, { "Detune", 0, 100, 15 },
    { "PWM", 0, 100, 30 }, { "Cutoff", 0, 100, 55 }, { "Reso", 0, 100, 30 }, { "Env", 0, 100, 40 },
    { "Decay", 0, 100, 40 }, { "Attack", 0, 100, 0 }, { "Decay", 0, 100, 40 }, { "Sustain", 0, 100, 70 },
    { "Release", 0, 100, 25 }, { "Vibrato", 0, 100, 20 }, { "Glide", 0, 100, 0 }, { "Tune", -12, 12, 0 },
    { "Level", 0, 100, 70 },
    /* the pad */
    { "Wave", 0, VX_NWAVE - 1, 0 }, { "Detune", 0, 100, 40 }, { "Octave", -1, 1, 0 },
    { "Chord", 0, SQ_NCHORD - 1, 0 }, { "Cutoff", 0, 100, 50 }, { "Reso", 0, 100, 15 }, { "LFO Depth", 0, 100, 25 },
    { "LFO Rate", 0, 100, 20 }, { "Attack", 0, 100, 55 }, { "Decay", 0, 100, 50 }, { "Sustain", 0, 100, 80 },
    { "Release", 0, 100, 55 }, { "Chorus", 0, 100, 50 }, { "Level", 0, 100, 70 }, { "Tune", -12, 12, 0 },
    /* each voice's sends, pan, keys (the bass's keys transpose its sequence; the lead's and pad's play over) */
    VOX(10, 5, 0, KM_TRANSPOSE), VOX(30, 25, 15, KM_PLAY), VOX(25, 40, 0, KM_PLAY),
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

void ac_param_text(int i, int v, char *b)
{
    static const char *const WAVE[VX_NWAVE] = { "Saw", "Pulse", "Tri" };
    static const char *const WAVE_B[LB_NWAVE] = { "Off", "Saw", "Pulse", "Tri", "Sub" };
    static const char *const DLY[9] = { "", "1/16", "1/8", "3/16", "1/4", "5/16", "3/8", "7/16", "1/2" };
    static const char *const MIDI[4] = { "Off", "Notes", "Clock", "Both" };
    b[0] = 0;
    if (i >= P_VOX && i < P_NSET) {
        int k = (i - P_VOX) % AC_NVK;
        if (k == VK_KEYS)
            cpy(b, v ? "Play" : "Transpose");
        else if (k == VK_PAN && v == 0)
            cpy(b, "C");
        else if (k == VK_PAN) {
            b[0] = v < 0 ? 'L' : 'R';
            itoa_s(v < 0 ? -v : v, b + 1);
        } else
            itoa_s(v, b);
        return;
    }
    switch (i) {
    case P_TEMPO: with_unit(b, v, " BPM", 0); break;
    case P_SWING: with_unit(b, 50 + v / 4, "%", 0); break;
    case P_ROOT: cpy(b, AC_NOTE_NAME[(unsigned)v % 12u]); break;
    case P_SCALE: cpy(b, SQ_SCALE_NAME[(unsigned)v < SQ_NSCALE ? v : 0]); break;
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
    case P_B_TUNE: case P_L_TUNE: case P_P_TUNE: with_unit(b, v, " st", 1); break;
    case P_B_SLIDE: with_unit(b, v, " ms", 0); break;
    case P_L_WA: case P_P_WAVE: cpy(b, WAVE[(unsigned)v < VX_NWAVE ? v : 0]); break;
    case P_L_WB: cpy(b, WAVE_B[(unsigned)v < LB_NWAVE ? v : 0]); break;
    case P_L_DET:
        if (v <= 50)
            with_unit(b, v / 2, " ct", 0);
        else
            cpy(b, "Sync "), itoa_s((v - 50) * 24 / 50, b + 5);
        break;
    case P_P_OCT: with_unit(b, v, "", 1); break;
    case P_P_CHORD: cpy(b, v ? SQ_CHORD_NAME[(unsigned)v < SQ_NCHORD ? v : 0] : "As played"); break;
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

/* ------------------------------------------------------------ the pages --- */
static const int8_t PAGE_BASS[4][4] = {
    { P_B_CUT, P_B_RES, P_B_ENV, P_B_DEC }, { P_B_ACC, P_B_DRV, P_B_TONE, P_B_LVL },
    { P_B_WAVE, P_B_TUNE, P_B_SLIDE, P_V(SQ_BASS, VK_KEYS) },
    { P_V(SQ_BASS, VK_DELAY), P_V(SQ_BASS, VK_VERB), P_V(SQ_BASS, VK_PAN), -1 },
};
static const int8_t PAGE_LEAD[5][4] = {
    { P_L_WA, P_L_WB, P_L_DET, P_L_PWM }, { P_L_CUT, P_L_RES, P_L_ENV, P_L_DEC }, { P_L_A, P_L_D, P_L_S, P_L_R },
    { P_L_VIB, P_L_GLIDE, P_L_TUNE, P_L_LVL },
    { P_V(SQ_LEAD, VK_DELAY), P_V(SQ_LEAD, VK_VERB), P_V(SQ_LEAD, VK_PAN), P_V(SQ_LEAD, VK_KEYS) },
};
static const int8_t PAGE_PAD[5][4] = {
    { P_P_WAVE, P_P_DET, P_P_OCT, P_P_CHORD }, { P_P_CUT, P_P_RES, P_P_LFOD, P_P_LFOR },
    { P_P_A, P_P_D, P_P_S, P_P_R }, { P_P_CHO, P_P_LVL, P_P_TUNE, P_V(SQ_PAD, VK_KEYS) },
    { P_V(SQ_PAD, VK_DELAY), P_V(SQ_PAD, VK_VERB), P_V(SQ_PAD, VK_PAN), -1 },
};
static const int8_t PAGE_SPACE[3][4] = {
    { P_DLY_T, P_DLY_FB, P_DLY_TONE, P_VERB }, { P_DRIVE, P_DJ, P_SWING, P_TEMPO }, { P_ROOT, P_SCALE, -1, -1 },
};
static const char *const NAME_BASS[4] = { "Filter", "Drive", "Osc", "Sends" };
static const char *const NAME_LEAD[5] = { "Osc", "Filter", "Amp", "Mod", "Sends" };
static const char *const NAME_PAD[5] = { "Osc", "Filter", "Amp", "Space", "Sends" };
static const char *const NAME_SPACE[3] = { "Delay", "Master", "Key" };

int ac_pages(int v)
{
    return v == SQ_BASS ? 4 : v == SQ_LEAD ? 5 : v == SQ_PAD ? 5 : 3;
}

const char *ac_page_name(int v, int page)
{
    if (page < 0 || page >= ac_pages(v))
        return "";
    return v == SQ_BASS ? NAME_BASS[page] : v == SQ_LEAD ? NAME_LEAD[page] : v == SQ_PAD ? NAME_PAD[page]
                                                                                       : NAME_SPACE[page];
}

int ac_page_param(int v, int page, int k)
{
    if (page < 0 || page >= ac_pages(v) || k < 0 || k > 3)
        return -1;
    return v == SQ_BASS ? PAGE_BASS[page][k] : v == SQ_LEAD ? PAGE_LEAD[page][k] : v == SQ_PAD ? PAGE_PAD[page][k]
                                                                                             : PAGE_SPACE[page][k];
}

/* ------------------------------------------------------------ commands --- */
enum { C_SET, C_RELOAD, C_PLAY, C_STOP, C_KEY_ON, C_KEY_OFF, C_PICK, C_CHAIN, C_OCT, C_SEQ, C_MUTE, C_PANIC,
       C_REMOTE, C_CLOCK, C_DUO, C_HEAT };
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
void ac_key(int v, int note, int on) { post(on ? C_KEY_ON : C_KEY_OFF, v, note); }
void ac_pick(int v, int bank, int now, int alone) { post(C_PICK, v, bank | (now ? 0x100 : 0) | (alone ? 0x200 : 0)); }
void ac_chain(int v, int on) { post(C_CHAIN, v, on); }
void ac_octave(int v, int oct) { post(C_OCT, v, oct); }
void ac_seq(int v, int on) { post(C_SEQ, v, on); }
void ac_mute(int v, int on) { post(C_MUTE, v, on); }
void ac_panic(void) { post(C_PANIC, 0, 0); }
void ac_remote(int on) { post(C_REMOTE, on, 0); }
void ac_clock(int msg) { post(C_CLOCK, msg, 0); }
void ac_duo(int cc, int v) { post(C_DUO, cc, v); }
void ac_heat(int h) { post(C_HEAT, h, 0); }

/* -------------------------------------------------------------- state --- */
ac_set_t ac_set AC_POOL;
sq_t ac_sq;
volatile uint8_t ac_playing, ac_ext;
volatile float ac_bpm = 126.0f;
volatile float ac_level[SQ_NVOICE], ac_glow[SQ_NVOICE];
volatile uint8_t ac_note[SQ_NVOICE];
volatile uint32_t ac_notes, ac_ticks;

static int16_t par[P_NPARAMS];
static acid_t bass;
static lead_t lead;
static pad_t pad AC_POOL;
static float send_d[SQ_NVOICE], send_r[SQ_NVOICE], pan_l[SQ_NVOICE], pan_r[SQ_NVOICE];
static float tune_dev;                 /* the device's tune, semitones */
static uint8_t remote;
static float remote_g = 1.0f;
static float peak[SQ_NVOICE];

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
static void midi_note(int v, int on, int n, int vel)
{
    if (remote || par[P_DUO] == AC_DUO_LEAD || !(par[P_MIDI] == AC_MIDI_NOTES || par[P_MIDI] == AC_MIDI_BOTH))
        return;
    ac_midi_out((on ? 0x90u : 0x80u) | (uint32_t)((par[P_MCH] + v) & 15), (uint32_t)n & 127u,
                on ? (uint32_t)vel : 0u);
}
static void midi_rt(uint32_t st)
{
    if (!remote && (par[P_MIDI] == AC_MIDI_CLOCK || par[P_MIDI] == AC_MIDI_BOTH || par[P_DUO] == AC_DUO_LEAD))
        ac_midi_out(st, 0, 0);
}

/* ------------------------------------------------- the voices: who plays --- */
/* the notes sounding from the sequencer and from the keys, so a note-off finds them and MIDI out matches */
static int seq_note[SQ_NVOICE];        /* the mono voices' sequenced note (-1 none) */
static int pad_seq[4], pad_nseq;       /* the pad's sequenced chord */
#define NKEY 8
typedef struct {
    int note[NKEY];
    int n;
} keys_t;
static keys_t keys[SQ_NVOICE];
static int pad_key_chord[NKEY];        /* the chord each held pad key started */

static void mono_on(int v, int note, int acc, int legato)
{
    if (v == SQ_BASS)
        acid_note(&bass, note, acc, legato);
    else
        lead_note(&lead, note, acc, legato);
}
static void mono_off(int v)
{
    if (v == SQ_BASS)
        acid_gate_off(&bass);
    else
        lead_gate_off(&lead);
}

static void played(int v, int note)
{
    ac_glow[v] = 1.0f;
    ac_note[v] = (uint8_t)note;
    ac_notes++;
}

/* the sequencer's events */
static void seq_out(void *ctx, int v, int type, int note, int acc, int slide, int chord)
{
    (void)ctx;
    if (v == SQ_PAD) {
        int i;
        for (i = 0; i < pad_nseq; i++) {
            pad_note_off(&pad, pad_seq[i]);
            midi_note(v, 0, pad_seq[i], 0);
        }
        pad_nseq = 0;
        if (type == SQ_ON) {
            pad_nseq = sq_chord(note, chord != CH_NONE ? chord : par[P_P_CHORD], pad_seq);
            for (i = 0; i < pad_nseq; i++) {
                pad_note_on(&pad, pad_seq[i]);
                midi_note(v, 1, pad_seq[i], acc ? 127 : 96);
            }
            played(v, note);
        }
        return;
    }
    if (type == SQ_ON) {
        int was = seq_note[v];
        mono_on(v, note, acc, slide);
        midi_note(v, 1, note, acc ? 127 : 96);   /* on before off: a slide is legato on a synth that follows */
        if (was >= 0 && was != note)
            midi_note(v, 0, was, 0);
        seq_note[v] = note;
        played(v, note);
    } else {
        if (!keys[v].n)
            mono_off(v);
        if (seq_note[v] >= 0)
            midi_note(v, 0, seq_note[v], 0);
        seq_note[v] = -1;
    }
}

static void key_on(int v, int note)
{
    keys_t *k = &keys[v];
    int i, j;
    if ((unsigned)v >= SQ_NVOICE || note < 0 || note > 127)
        return;
    if (sq_key(&ac_sq, v, note))
        return;                        /* a transpose */
    for (i = 0; i < k->n; i++)         /* held already: to the top */
        if (k->note[i] == note) {
            for (j = i; j < k->n - 1; j++)
                k->note[j] = k->note[j + 1];
            k->n--;
            break;
        }
    if (k->n >= NKEY) {
        for (j = 0; j < NKEY - 1; j++)
            k->note[j] = k->note[j + 1];
        k->n--;
    }
    if (v == SQ_PAD) {
        int ns[4], n = sq_chord(note, par[P_P_CHORD], ns);
        pad_key_chord[k->n] = par[P_P_CHORD];
        for (i = 0; i < n; i++)
            pad_note_on(&pad, ns[i]);
    } else {
        mono_on(v, note, 0, k->n > 0);
    }
    k->note[k->n++] = note;
    midi_note(v, 1, note, 100);
    played(v, note);
}

static void key_off(int v, int note)
{
    keys_t *k = &keys[v];
    int i, j;
    if ((unsigned)v >= SQ_NVOICE)
        return;
    for (i = 0; i < k->n; i++)
        if (k->note[i] == note)
            break;
    if (i == k->n)
        return;                        /* not held (a transpose, or gone) */
    if (v == SQ_PAD) {
        int ns[4], n = sq_chord(note, pad_key_chord[i], ns), m;
        for (m = 0; m < n; m++)
            pad_note_off(&pad, ns[m]);
        for (j = i; j < k->n - 1; j++)
            pad_key_chord[j] = pad_key_chord[j + 1];
    }
    for (j = i; j < k->n - 1; j++)
        k->note[j] = k->note[j + 1];
    k->n--;
    midi_note(v, 0, note, 0);
    if (v != SQ_PAD) {
        if (i == k->n && k->n > 0)
            mono_on(v, k->note[k->n - 1], 0, 1);   /* the last note let go: back to the one under it */
        else if (k->n == 0 && seq_note[v] < 0)
            mono_off(v);
    }
}

static void all_quiet(void)
{
    int v;
    sq_stop(&ac_sq);
    acid_gate_off(&bass);
    lead_gate_off(&lead);
    pad_all_off(&pad);
    pad_nseq = 0;
    for (v = 0; v < SQ_NVOICE; v++) {
        keys[v].n = 0;
        seq_note[v] = -1;
        if (!remote && par[P_MIDI] != AC_MIDI_OFF)
            ac_midi_out(0xB0u | (uint32_t)((par[P_MCH] + v) & 15), 123u, 0u);   /* all notes off */
    }
}

/* ------------------------------------------------------------ apply --- */
static void tune_voices(void)
{
    bass.tune = ((float)par[P_B_TUNE] + tune_dev) * (1.0f / 12.0f);
    lead.tune = ((float)par[P_L_TUNE] + tune_dev) * (1.0f / 12.0f);
    pad.tune = ((float)par[P_P_TUNE] + tune_dev) * (1.0f / 12.0f);
}

static void pan_of(int v)
{
    float p = (float)par[P_V(v, VK_PAN)] * 0.01f;  /* -0.5..0.5 */
    pan_l[v] = fm_sqrtf(0.5f - p);     /* equal power: 0.71 each in the middle */
    pan_r[v] = fm_sqrtf(0.5f + p);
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
    if (p >= P_VOX && p < P_NSET) {
        int vv = (p - P_VOX) / AC_NVK, k = (p - P_VOX) % AC_NVK;
        switch (k) {
        case VK_DELAY: send_d[vv] = pct(v) * pct(v); break;
        case VK_VERB: send_r[vv] = pct(v) * pct(v); break;
        case VK_PAN: pan_of(vv); break;
        default: ac_set.seq.keymode[vv] = (uint8_t)v; break;
        }
        return;
    }
    switch (p) {
    case P_TEMPO: if (!ac_ext) { ac_bpm = (float)v; echo_time(); } break;
    case P_SWING: ac_set.seq.swing = (uint8_t)v; break;
    case P_ROOT: ac_set.seq.root = (uint8_t)v; break;
    case P_SCALE: ac_set.seq.scale = (uint8_t)v; break;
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
    case P_B_TUNE: case P_L_TUNE: case P_P_TUNE: tune_voices(); break;
    case P_B_SLIDE: bass.slide_ms = (float)v; break;
    case P_L_WA: lead.wave_a = v; break;
    case P_L_WB: lead.wave_b = v; break;
    case P_L_DET: lead.detune = pct(v); break;
    case P_L_PWM: lead.pwm = pct(v); break;
    case P_L_CUT: lead.cutoff = pct(v); break;
    case P_L_RES: lead.reso = pct(v); break;
    case P_L_ENV: lead.env = pct(v); break;
    case P_L_DEC: lead.decay = pct(v); break;
    case P_L_A: lead.attack = pct(v); break;
    case P_L_D: lead.dec = pct(v); break;
    case P_L_S: lead.sustain = pct(v); break;
    case P_L_R: lead.release = pct(v); break;
    case P_L_VIB: lead.vibrato = pct(v); break;
    case P_L_GLIDE: lead.glide = pct(v); break;
    case P_L_LVL: lead.level = pct(v); break;
    case P_P_WAVE: pad.wave = v; break;
    case P_P_DET: pad.detune = pct(v); break;
    case P_P_OCT: pad.octave = v; break;
    case P_P_CHORD: pad.chord = v; break;
    case P_P_CUT: pad.cutoff = pct(v); break;
    case P_P_RES: pad.reso = pct(v); break;
    case P_P_LFOD: pad.lfo_depth = pct(v); break;
    case P_P_LFOR: pad.lfo_rate = pct(v); break;
    case P_P_A: pad.attack = pct(v); break;
    case P_P_D: pad.decay = pct(v); break;
    case P_P_S: pad.sustain = pct(v); break;
    case P_P_R: pad.release = pct(v); break;
    case P_P_CHO: pad.chorus = pct(v); break;
    case P_P_LVL: pad.level = pct(v); break;
    case P_TUNE: tune_dev = (float)v * 0.01f; tune_voices(); break;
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
    return AC_SR * 60.0f / (fm_maxf(ac_bpm, 20.0f) * (float)SQ_PPQN);
}

static void tick(void)
{
    sq_tick(&ac_sq);
    ac_ticks++;
    if (!ac_ext && ++clk_div >= SQ_PPQN / 24) {
        clk_div = 0;
        midi_rt(0xF8u);
    }
}

static void play_start(void)
{
    all_quiet();
    sq_start(&ac_sq);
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

/* ------------------------------------------------------------ drain --- */
static void drain(void)
{
    while (q_r != q_w) {
        uint32_t c = q[q_r % QN];
        int a = (int)(c >> 16 & 0xFFu), b = (int)(int16_t)(c & 0xFFFFu), p;
        BARRIER();
        q_r++;
        switch (c >> 24) {
        case C_SET:
            if (a < P_NPARAMS)
                apply(a, b);
            break;
        case C_RELOAD:
            all_quiet();
            ac_playing = 0;
            for (p = 0; p < P_NSET; p++)
                apply(p, ac_set.par[p]);
            sq_init(&ac_sq, &ac_set.seq, seq_out, 0);
            for (p = 0; p < SQ_NVOICE; p++)
                if (ac_set.seq.chain[p].count)
                    sq_chain(&ac_sq, p, 1);
            break;
        case C_PLAY: play_start(); break;
        case C_STOP: play_stop(); break;
        case C_KEY_ON: key_on(a, b); break;
        case C_KEY_OFF: key_off(a, b); break;
        case C_PICK: sq_pick(&ac_sq, a, b & 0xFF, (b >> 8) & 1, (b >> 9) & 1); break;
        case C_CHAIN: sq_chain(&ac_sq, a, b); break;
        case C_OCT: sq_octave(&ac_sq, a, b); break;
        case C_SEQ:
            sq_seq(&ac_sq, a, b);
            break;
        case C_MUTE: sq_mute(&ac_sq, a, b); break;
        case C_PANIC:
            all_quiet();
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
                    ext_pending = SQ_PPQN / 24 - 1;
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
    int v = (int)ch - par[P_MCH];
    if (st == 0xF8u)
        ac_clock(AC_CLK_TICK);
    else if (st == 0xFAu)
        ac_clock(AC_CLK_START);
    else if (st == 0xFBu)
        ac_clock(AC_CLK_CONTINUE);
    else if (st == 0xFCu)
        ac_clock(AC_CLK_STOP);
    else if (ch == AC_DUO_CH && type == 0xB0u) {   /* kept whatever Duo says: the screen acts on them as the follow */
        if (d1 == AC_CC_HELLO)
            ac_duo_peer = (uint8_t)d2, ac_duo_heard++;
        else if (d1 == AC_CC_ROOT)
            ac_duo_root = (uint8_t)(d2 % 12u), ac_duo_heard++;
        else if (d1 == AC_CC_SECTION)
            ac_duo_section = (uint8_t)d2, ac_duo_sections++;
        else if (d1 == AC_CC_FILL)
            ac_duo_fill = d2 >= 64u, ac_duo_fills++;
    } else if (v >= 0 && v < SQ_NVOICE && (type == 0x90u || type == 0x80u))
        ac_key(v, (int)(d1 & 127u), type == 0x90u && d2 > 0u);
}

/* --------------------------------------------------------------- render --- */
#define BLK 64
static void render_chunk(int32_t *out, uint32_t n, float gain)
{
    float b[BLK], l[BLK], pl[BLK], pr[BLK];
    uint32_t j;
    int v;
    for (j = 0; j < n; j++)
        b[j] = l[j] = pl[j] = pr[j] = 0.0f;
    acid_render(&bass, b, (int)n);
    lead_render(&lead, l, (int)n);
    pad_render(&pad, pl, pr, (int)n);
    dj_fc += (dj_fc_t - dj_fc) * 0.2f;
    if (dj_mode) {
        vx_svf_set(&dj_l, dj_fc, 0.35f, AC_SR);
        dj_r.a1 = dj_l.a1, dj_r.a2 = dj_l.a2, dj_r.a3 = dj_l.a3;
    }
    for (j = 0; j < n; j++) {
        float el, er, wl, wr, ol, or_, ds, rs;
        float pm = (pl[j] + pr[j]) * 0.5f;
        ds = b[j] * send_d[0] + l[j] * send_d[1] + pm * send_d[2];
        rs = b[j] * send_r[0] + l[j] * send_r[1] + pm * send_r[2];
        echo_step(ds, &el, &er);
        reverb((rs + (el + er) * 0.2f) * 0.55f, &wl, &wr);
        ol = b[j] * pan_l[0] + l[j] * pan_l[1] + pl[j] + el + wl * 1.2f;
        or_ = b[j] * pan_r[0] + l[j] * pan_r[1] + pr[j] + er + wr * 1.2f;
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
        ol *= 1.2f * gain * remote_g;
        or_ *= 1.2f * gain * remote_g;
        out[2 * j] = (int32_t)(fm_tanhf(ol) * 8300000.0f);
        out[2 * j + 1] = (int32_t)(fm_tanhf(or_) * 8300000.0f);
        if (fm_fabsf(b[j]) > peak[0])
            peak[0] = fm_fabsf(b[j]);
        if (fm_fabsf(l[j]) > peak[1])
            peak[1] = fm_fabsf(l[j]);
        if (fm_fabsf(pm) > peak[2])
            peak[2] = fm_fabsf(pm);
    }
    vx_svf_flush(&dj_l);
    vx_svf_flush(&dj_r);
    for (v = 0; v < SQ_NVOICE; v++) {
        float k = fm_minf((float)n * (6.0f / AC_SR), 1.0f);
        ac_level[v] = fm_maxf(peak[v] * 2.0f, ac_level[v] * (1.0f - k));
        ac_glow[v] *= 1.0f - fm_minf((float)n * (5.0f / AC_SR), 1.0f);
        peak[v] = 0.0f;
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
    lead_init(&lead, AC_SR);
    pad_init(&pad, AC_SR);
    dj_l.ic1 = dj_l.ic2 = dj_r.ic1 = dj_r.ic2 = 0.0f;
    for (i = 0; i < SQ_NVOICE; i++) {
        seq_note[i] = -1;
        keys[i].n = 0;
    }
    pad_nseq = 0;
    ac_set_recipe(0, &ac_set);
    for (i = 0; i < P_NPARAMS; i++)
        apply(i, i < P_NSET ? ac_set.par[i] : PARAMS[i].def);
    sq_init(&ac_sq, &ac_set.seq, seq_out, 0);
    for (i = 0; i < SQ_NVOICE; i++)
        if (ac_set.seq.chain[i].count)
            sq_chain(&ac_sq, i, 1);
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
    return sq_set_valid(&s->seq);
}

/* the factory sets: one for each theme's colour. Each: a key, a tempo, a sound, four banks a voice rolled from
 * its seeds (bank 0 the plainest), and the three voices linked with a chain on the bass running the song. */
typedef struct {
    const char *name;
    uint8_t root, scale, tempo, swing;
    uint32_t seed;
    int8_t cut, res, env, dec, acc, drv, wave;     /* the bass */
} recipe_t;
static const recipe_t RECIPE[AC_NSET] = {
    { "Sunburst", 9, SC_MINOR, 126, 10, 11, 30, 70, 60, 30, 70, 0, 0 },
    { "Phosphor", 4, SC_PHRYGIAN, 132, 0, 23, 25, 82, 70, 20, 80, 20, 0 },
    { "Ultraviolet", 2, SC_DORIAN, 120, 30, 37, 38, 65, 45, 50, 55, 0, 1 },
    { "Cobalt", 7, SC_PENT, 124, 15, 41, 20, 75, 75, 25, 65, 35, 0 },
    { "Ember", 0, SC_MINOR, 138, 5, 59, 32, 88, 65, 15, 85, 55, 1 },
};

const char *ac_set_title(int i) { return RECIPE[(unsigned)i < AC_NSET ? i : 0].name; }

void ac_set_recipe(int i, ac_set_t *s)
{
    const recipe_t *r = &RECIPE[(unsigned)i < AC_NSET ? i : 0];
    int p, v, b;
    uint8_t *raw = (uint8_t *)s;
    for (p = 0; p < (int)sizeof *s; p++)
        raw[p] = 0;
    s->magic = AC_SET_MAGIC;
    s->format = AC_SET_FORMAT;
    cpy(s->name, r->name);
    for (p = 0; p < P_NSET; p++)
        s->par[p] = PARAMS[p].def;
    s->par[P_ROOT] = r->root;
    s->par[P_SCALE] = r->scale;
    s->par[P_TEMPO] = r->tempo;
    s->par[P_SWING] = r->swing;
    s->par[P_B_CUT] = r->cut;
    s->par[P_B_RES] = r->res;
    s->par[P_B_ENV] = r->env;
    s->par[P_B_DEC] = r->dec;
    s->par[P_B_ACC] = r->acc;
    s->par[P_B_DRV] = r->drv;
    s->par[P_B_WAVE] = r->wave;
    sq_set_default(&s->seq);
    s->seq.root = r->root;
    s->seq.scale = r->scale;
    s->seq.swing = r->swing;
    for (v = 0; v < SQ_NVOICE; v++) {
        for (b = 0; b < 4; b++)
            sq_roll(&s->seq.bank[v][b], v, r->root, r->scale, r->seed * 16u + (uint32_t)(v * 4 + b));
        s->seq.keymode[v] = (uint8_t)s->par[P_V(v, VK_KEYS)];
        s->seq.link[v] = 1;
    }
    /* the song: A A B A, C C B A (bank 0 twice, then 1, 0; 2 twice, 1, 3) */
    {
        static const uint8_t SONG[6][2] = { { 0, 2 }, { 1, 1 }, { 0, 1 }, { 2, 2 }, { 1, 1 }, { 3, 1 } };
        sq_chain_t *c = &s->seq.chain[SQ_BASS];
        c->count = 6;
        for (b = 0; b < 6; b++) {
            c->bank[b] = SONG[b][0];
            c->reps[b] = SONG[b][1];
        }
    }
}

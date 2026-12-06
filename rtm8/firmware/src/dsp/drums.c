/* SPDX-License-Identifier: GPL-3.0-only */
/* RTM-8's drums (drums.h): six synthesised drum voices, three models each. RedtailWorks. */
#include "drums.h"
#include "fastmath.h"

const char *const DR_LANE_NAME[DR_NLANE] = { "Kick", "Snare", "Closed Hat", "Open Hat", "Clap", "Perc" };
const char *const DR_LANE_SHORT[DR_NLANE] = { "BD", "SD", "CH", "OH", "CP", "PC" };
const char *const DR_MODEL_NAME[DR_NLANE][DR_NMODEL] = {
    { "Boom", "Punch", "Tight" }, { "Snap", "Crack", "Tick" }, { "Metal", "Sizzle", "Thin" },
    { "Metal", "Sizzle", "Thin" }, { "Room", "Slap", "Dry" }, { "Tom", "Rim", "Cowbell" },
};

/* each lane's loudness against the others */
static const float LANE_G[DR_NLANE] = { 1.3f, 0.55f, 0.75f, 0.7f, 0.6f, 0.55f };
/* the hats' metal: six squares at the classic ratios (Hz at Tune 0) */
static const float METAL[6] = { 205.3f, 304.4f, 369.6f, 522.7f, 540.0f, 800.0f };

#define OFF 0.0015f                    /* an envelope under this: the lane is quiet */

static float fall(float tau, float sr) { return fm_expf(-1.0f / (fm_maxf(tau, 0.0002f) * sr)); }
static float ktime(float k, float lo, float hi) { return lo * fm_powf(hi / lo, fm_clampf(k, 0.0f, 1.0f)); }

static void svf_set(dr_svf_t *f, float fc, float q, float sr)
{
    float g;
    fc = fm_clampf(fc, 30.0f, 0.42f * sr);
    g = fm_tanf(FM_PI * fc / sr);
    f->k = 1.0f / fm_maxf(q, 0.3f);
    f->a1 = 1.0f / (1.0f + g * (g + f->k));
    f->a2 = g * f->a1;
    f->a3 = g * f->a2;
}

/* one sample: the band-pass in *bp, the high-pass returned */
static inline float svf_run(dr_svf_t *f, float x, float *bp)
{
    float v3 = x - f->ic2, v1 = f->a1 * f->ic1 + f->a2 * v3, v2 = f->ic2 + f->a2 * f->ic1 + f->a3 * v3;
    f->ic1 = 2.0f * v1 - f->ic1;
    f->ic2 = 2.0f * v2 - f->ic2;
    *bp = v1;
    return x - f->k * v1 - v2;
}

static inline float nz(dr_t *d)
{
    d->noise = d->noise * 1664525u + 1013904223u;
    return (float)(int32_t)d->noise * (1.0f / 2147483648.0f);
}

static inline float sq(float ph) { return ph < 0.5f ? 1.0f : -1.0f; }
static inline float wrap(float ph) { return ph >= 1.0f ? ph - 1.0f : ph; }

void dr_init(dr_t *d, float sr)
{
    int i;
    d->noise = 22222u;
    for (i = 0; i < DR_NLANE; i++) {
        dr_lane_t *L = &d->l[i];
        L->model = 0;
        L->tune = 0.0f;
        L->decay = 0.5f;
        L->tone = 0.5f;
        L->level = 0.8f;
        L->pan_l = L->pan_r = 0.7071f;
        L->send_d = L->send_r = 0.0f;
        L->on = 0;
        d->glow[i] = 0.0f;
    }
    d->sr = sr;
    d->duck = 0.0f;
}

void dr_kill(dr_t *d)
{
    int i;
    for (i = 0; i < DR_NLANE; i++) {
        d->l[i].on = 0;
        d->l[i].f.ic1 = d->l[i].f.ic2 = 0.0f;
    }
    d->duck = 0.0f;
}

void dr_hit(dr_t *d, int lane, float vel)
{
    dr_lane_t *L;
    float sr = d->sr, tn, k;
    int m, i;
    if ((unsigned)lane >= DR_NLANE)
        return;
    L = &d->l[lane];
    m = (unsigned)L->model < DR_NMODEL ? L->model : 0;
    tn = fm_exp2f(fm_clampf(L->tune, -1.0f, 1.0f));
    k = L->decay;
    L->vel = fm_clampf(vel, 0.0f, 1.0f);
    L->t = 0;
    L->on = 1;
    L->amp = 1.0f;
    L->amp2 = 1.0f;
    L->ph = L->ph2 = 0.0f;
    L->click = 1.0f;
    L->penv = 1.0f;
    d->glow[lane] = 1.0f;
    switch (lane) {
    case DR_BD: {
        static const float BASE[3] = { 49.0f, 54.0f, 64.0f };
        static const float SWEEP[3] = { 1.6f, 3.5f, 0.6f };
        static const float PTAU[3] = { 0.018f, 0.010f, 0.006f };
        static const float LO[3] = { 0.12f, 0.08f, 0.04f }, HI[3] = { 1.2f, 0.9f, 0.4f };
        L->inc = BASE[m] * tn / sr;
        L->sweep = m == DR_MODEL_TIGHT ? SWEEP[m] + 2.0f * L->tone : SWEEP[m];
        L->pdec = fall(PTAU[m], sr);
        L->adec = fall(ktime(k, LO[m], HI[m]), sr);
        L->adec2 = fall(0.0015f, sr);
        L->mix = m == DR_MODEL_PUNCH ? 0.3f + 0.7f * L->tone : 0.25f;     /* the click */
        L->drive = m == DR_MODEL_DEEP ? 1.0f + 3.0f * L->tone : m == DR_MODEL_PUNCH ? 2.2f : 1.2f;
        L->amp = 1.0f + 0.25f * L->vel;
        d->duck = 1.0f;
        break;
    }
    case DR_SD: {
        static const float F1[3] = { 238.0f, 185.0f, 300.0f }, F2[3] = { 476.0f, 330.0f, 450.0f };
        static const float BODY[3] = { 0.09f, 0.06f, 0.04f };
        static const float LO[3] = { 0.06f, 0.08f, 0.04f }, HI[3] = { 0.35f, 0.45f, 0.25f };
        static const float FC[3] = { 1800.0f, 1200.0f, 3000.0f };
        L->inc = F1[m] * tn / sr;
        L->inc2 = F2[m] * tn / sr;
        L->adec2 = fall(BODY[m] * (0.7f + 0.6f * k), sr);
        L->adec = fall(ktime(k, LO[m], HI[m]), sr);
        L->sweep = m == DR_MODEL_PUNCH ? 0.35f : 0.1f;
        L->pdec = fall(0.02f, sr);
        L->mix = (m == DR_MODEL_TIGHT ? 0.5f : 0.2f) + L->tone;          /* the snappy */
        svf_set(&L->f, FC[m] * (0.8f + 0.4f * L->tone), 0.8f, sr);
        break;
    }
    case DR_CH:
    case DR_OH: {
        static const float MIX[3] = { 0.15f, 0.65f, 0.45f };               /* noise against the metal */
        static const float FC[3] = { 7500.0f, 8500.0f, 10000.0f };
        float lo = lane == DR_CH ? (m == DR_MODEL_TIGHT ? 0.012f : 0.018f) : 0.08f;
        float hi = lane == DR_CH ? (m == DR_MODEL_TIGHT ? 0.12f : 0.18f) : 1.2f;
        for (i = 0; i < 6; i++)
            L->m[i] = (float)i * 0.17f;
        L->inc = tn / sr;
        L->mix = MIX[m];
        L->adec = fall(ktime(k, lo, hi), sr);
        svf_set(&L->f, FC[m] * fm_exp2f((L->tone - 0.5f) * 1.2f), 0.9f, sr);
        if (lane == DR_CH && d->l[DR_OH].on)
            d->l[DR_OH].adec = fall(0.004f, sr);                         /* the closed hat closes the open */
        break;
    }
    case DR_CP: {
        static const int N[3] = { 4, 3, 2 };
        static const float GAP[3] = { 0.010f, 0.009f, 0.007f };
        static const float FC[3] = { 1000.0f, 1200.0f, 1600.0f };
        static const float LO[3] = { 0.08f, 0.06f, 0.04f }, HI[3] = { 0.6f, 0.45f, 0.3f };
        L->bursts = N[m] - 1;
        L->gap = (uint32_t)(GAP[m] * sr);
        L->adec2 = fall(0.0035f, sr);
        L->adec = fall(ktime(k, LO[m], HI[m]), sr);
        L->amp = L->bursts ? 0.0f : 1.0f;
        svf_set(&L->f, FC[m] * fm_exp2f((L->tone - 0.5f) * 1.5f), 1.6f, sr);
        break;
    }
    default: {                                                            /* the perc */
        if (m == DR_MODEL_DEEP) {                                         /* a tom */
            L->inc = 110.0f * tn / sr;
            L->sweep = 0.4f + 1.0f * L->tone;
            L->pdec = fall(0.05f, sr);
            L->adec = fall(ktime(k, 0.08f, 0.9f), sr);
        } else if (m == DR_MODEL_PUNCH) {                                 /* a rim shot */
            L->inc = 455.0f * tn / sr;
            L->inc2 = 1667.0f * tn / sr;
            L->adec = fall(ktime(k, 0.008f, 0.08f), sr);
            L->adec2 = fall(0.001f, sr);
            L->mix = 0.2f + 0.8f * L->tone;
            svf_set(&L->f, 2500.0f, 0.7f, sr);
        } else {                                                          /* a cowbell */
            L->inc = 540.0f * tn / sr;
            L->inc2 = 800.0f * tn / sr;
            L->adec2 = fall(0.015f, sr);
            L->adec = fall(ktime(k, 0.08f, 0.6f), sr);
            svf_set(&L->f, 2600.0f * fm_exp2f((L->tone - 0.5f)), 2.0f, sr);
        }
        break;
    }
    }
}

void dr_render(dr_t *d, int n, float *ol, float *or_, float *osd, float *osr)
{
    int i, j;
    d->duck *= fm_expf(-(float)n / (0.15f * d->sr));
    for (i = 0; i < DR_NLANE; i++) {
        dr_lane_t *L = &d->l[i];
        float g, bp, x;
        int m = (unsigned)L->model < DR_NMODEL ? L->model : 0;
        d->glow[i] *= 0.96f;
        if (!L->on)
            continue;
        g = LANE_G[i] * L->level * (0.55f + 0.45f * L->vel);
        for (j = 0; j < n; j++) {
            switch (i) {
            case DR_BD: {
                float f = L->inc * (1.0f + L->sweep * L->penv);
                x = fm_sin_turns(L->ph) * L->amp + L->click * L->mix * nz(d);
                x = fm_tanhf(x * L->drive) / fm_minf(1.0f + 0.25f * (L->drive - 1.0f), 1.6f);
                L->ph = wrap(L->ph + f);
                L->penv *= L->pdec;
                L->amp *= L->adec;
                L->click *= L->adec2;
                break;
            }
            case DR_SD: {
                float body, hp = svf_run(&L->f, nz(d), &bp), p = 1.0f + L->sweep * L->penv;
                body = (fm_sin_turns(L->ph) + 0.55f * fm_sin_turns(L->ph2)) * L->amp2;
                x = body * 0.8f + hp * L->mix * L->amp;
                L->ph = wrap(L->ph + L->inc * p);
                L->ph2 = wrap(L->ph2 + L->inc2 * p);
                L->penv *= L->pdec;
                L->amp *= L->adec;
                L->amp2 *= L->adec2;
                break;
            }
            case DR_CH:
            case DR_OH: {
                float metal = 0.0f;
                int o;
                for (o = 0; o < 6; o++) {
                    L->m[o] = wrap(L->m[o] + METAL[o] * L->inc);
                    metal += sq(L->m[o]);
                }
                x = svf_run(&L->f, metal * (1.0f / 3.0f) * (1.0f - L->mix) + nz(d) * L->mix, &bp);
                x = (x + 0.5f * bp) * L->amp;
                L->amp *= L->adec;
                break;
            }
            case DR_CP:
                if (L->bursts && L->t && L->t % L->gap == 0) {
                    L->amp2 = 1.0f;
                    if (--L->bursts == 0)
                        L->amp = 1.0f;
                }
                svf_run(&L->f, nz(d), &bp);
                x = bp * 2.2f * (L->amp2 + 0.55f * L->amp);
                L->amp *= L->adec;
                L->amp2 *= L->adec2;
                break;
            default:
                if (m == DR_MODEL_DEEP) {
                    x = fm_sin_turns(L->ph) * L->amp;
                    L->ph = wrap(L->ph + L->inc * (1.0f + L->sweep * L->penv));
                    L->penv *= L->pdec;
                } else if (m == DR_MODEL_PUNCH) {
                    float hp = svf_run(&L->f, nz(d), &bp);
                    x = (0.6f * fm_sin_turns(L->ph) + 0.4f * fm_sin_turns(L->ph2)) * L->amp + hp * L->mix * L->amp2;
                    L->ph = wrap(L->ph + L->inc);
                    L->ph2 = wrap(L->ph2 + L->inc2);
                    L->amp2 *= L->adec2;
                } else {
                    svf_run(&L->f, 0.5f * (sq(L->ph) + sq(L->ph2)), &bp);
                    x = bp * 1.6f * (0.6f * L->amp2 + 0.4f * L->amp);
                    L->ph = wrap(L->ph + L->inc);
                    L->ph2 = wrap(L->ph2 + L->inc2);
                    L->amp2 *= L->adec2;
                }
                L->amp *= L->adec;
                break;
            }
            x *= g;
            ol[j] += x * L->pan_l;
            or_[j] += x * L->pan_r;
            osd[j] += x * L->send_d;
            osr[j] += x * L->send_r;
            L->t++;
        }
        L->f.ic1 = fm_flush(L->f.ic1);
        L->f.ic2 = fm_flush(L->f.ic2);
        L->on = L->amp > OFF || (L->amp2 > OFF * 4.0f && (i == DR_SD || i == DR_CP || i == DR_PC)) || L->bursts;
        if (i == DR_BD || i == DR_CH || i == DR_OH || (i == DR_PC && m == DR_MODEL_DEEP))
            L->on = L->amp > OFF;
    }
}

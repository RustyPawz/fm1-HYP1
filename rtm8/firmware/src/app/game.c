/* SPDX-License-Identifier: GPL-3.0-only */
/* SQUELCH: the mini rhythm game RTM-8 and ACD-1 share (this file is the same in both; ui.c includes it after its
 * drawing helpers and gives it the gm_* hooks below). The groove keeps playing as it was: the notes of what is
 * playing, at its tempo, fall down four lanes to a line, and you press the lane's key as each one lands. Every hit
 * opens the bass's filter a little further (ac_heat), every miss closes it: play well and it squelches.
 *
 *   SEL + HOME     in (from any page); HOME out
 *   the title      KNOB 1 the level (Easy: the beats, Medium: the eighths, Hard: every note), KNOB 2 the length
 *                  (4, 8 or 16 bars); a lane key starts
 *   lane keys      white keys 1-4 (and 9-12, for the other hand), lit as a note reaches the line
 *   the score      PERFECT within 50 ms, GOOD within 110; a combo multiplies (up to x4); the best of each level
 *                  is kept until the power goes
 *
 * The hooks (ui.c): gm_step() the step playing (-1 none), gm_len() its pattern's length, gm_per_beat() steps a
 * beat, gm_note(lane, i) 1 when step i of what plays has a note in that lane, gm_col(lane), gm_lane_name(lane),
 * gm_what() what falls. */
#define GM_LANES 4
#define GM_AHEAD 8                     /* steps on the screen above the line */
#define GM_N 64                        /* notes alive at once */
#define GM_HIT_Y 120                   /* the line, in the field (0..143) */
#define GM_PERFECT 50u
#define GM_GOOD 110u
enum { GS_TITLE, GS_PLAY, GS_RESULT };
enum { GN_FREE, GN_WAIT, GN_HIT, GN_MISS };
static const char *const GM_LEVEL[3] = {"EASY", "MEDIUM", "HARD"};
static const uint8_t GM_BARS[3] = {4, 8, 16};

static struct {
    uint8_t on, state, level, bars;
    int last_step;                     /* the sequencer's step last seen */
    int32_t abs;                       /* steps since the round began (the step playing) */
    int32_t end;                       /* no notes after this step */
    uint32_t t0;                       /* when the step playing began (ms) */
    float step_ms;                     /* a step's length, measured */
    struct { int32_t at; uint8_t lane, st; } n[GM_N];
    uint32_t score, best[3];
    uint16_t combo, top, perfect, good, miss;
    float heat;
    int heat_sent;
    uint8_t grade;                     /* the last judgement shown: 0 none, 1 perfect, 2 good, 3 miss */
    uint8_t grade_lane;
    uint32_t grade_t;
    uint32_t keys;                     /* the keys last frame */
    uint32_t sig;
} gm;

#ifdef EN_HOST
static int gm_auto;                    /* the simulator's "gauto": every note pressed on its time */
#endif

static int gm_lane_of_key(int k)
{
    int w = white_of(k);
    if (w >= 0 && w < 4)
        return w;
    if (w >= 8 && w < 12)
        return w - 8;
    return -1;
}

static int gm_wanted(int i)            /* the level: which steps count */
{
    int pb = gm_per_beat();
    if (gm.level == 0)
        return i % pb == 0;
    if (gm.level == 1)
        return i % (pb > 1 ? pb / 2 : 1) == 0;
    return 1;
}

static void gm_spawn(int32_t at, int idx)
{
    int l, j;
    if (at >= gm.end || !gm_wanted(idx))
        return;
    for (l = 0; l < GM_LANES; l++) {
        if (!gm_note(l, idx))
            continue;
        for (j = 0; j < GM_N; j++)
            if (gm.n[j].st == GN_FREE) {
                gm.n[j].at = at, gm.n[j].lane = (uint8_t)l, gm.n[j].st = GN_WAIT;
                break;
            }
    }
}

static void gm_heat(float d)
{
    int h;
    gm.heat += d;
    gm.heat = gm.heat < 0.0f ? 0.0f : gm.heat > 1.0f ? 1.0f : gm.heat;
    h = (int)(gm.heat * 100.0f + 0.5f);
    if (h != gm.heat_sent) {
        gm.heat_sent = h;
        ac_heat(h);
    }
}

static void gm_judge(int g, int lane)
{
    gm.grade = (uint8_t)g, gm.grade_lane = (uint8_t)lane, gm.grade_t = plat_ms();
    if (g == 3) {
        gm.miss++;
        gm.combo = 0;
        gm_heat(-0.22f);
        return;
    }
    gm.combo++;
    if (gm.combo > gm.top)
        gm.top = gm.combo;
    {
        uint32_t mul = 1u + gm.combo / 16u;
        gm.score += (g == 1 ? 300u : 100u) * (mul > 4u ? 4u : mul);
    }
    if (g == 1)
        gm.perfect++, gm_heat(0.06f);
    else
        gm.good++, gm_heat(0.03f);
}

static float gm_pos(void)              /* where the music is, in steps since the round began */
{
    float f = (float)(plat_ms() - gm.t0) / gm.step_ms;
    return (float)gm.abs + (f > 0.98f ? 0.98f : f);
}

static void gm_start(void)
{
    int i, s = gm_step(), len = gm_len();
    memset(gm.n, 0, sizeof gm.n);
    gm.state = GS_PLAY;
    gm.score = gm.combo = gm.top = gm.perfect = gm.good = gm.miss = 0;
    gm.grade = 0;
    gm.abs = 0;
    gm.end = (int32_t)GM_BARS[gm.bars] * 4 * gm_per_beat() + 1;
    gm.last_step = s;
    gm.t0 = plat_ms();
    for (i = 1; i <= GM_AHEAD; i++)
        gm_spawn(i, ((s < 0 ? 0 : s) + i) % len);
    gm_heat(-1.0f);
    gm_heat(0.25f);
    gm.sig = 0;
}

static void gm_open(void)
{
    memset(&gm.n, 0, sizeof gm.n);
    gm.on = 1;
    gm.state = GS_TITLE;
    gm.keys = plat_keys();
    gm.step_ms = 60000.0f / (fm_maxf(ac_bpm, 20.0f) * (float)gm_per_beat());
    gm.last_step = gm_step();
    gm.t0 = plat_ms();
    gm.sig = 0;
    if (!ac_playing)
        ac_play();
    lcd_fill(0, 0, 240, 240, K_BG);
}

static void gm_close(void)
{
    gm.on = 0;
    gm.heat = 0.0f, gm.heat_sent = 0;
    ac_heat(0);
    memset(ui.sig, 0, sizeof ui.sig);
    lcd_fill(0, 0, 240, 240, K_BG);
}

static void gm_follow(void)            /* the sequencer moved on: a new step */
{
    int s = gm_step();
    uint32_t now = plat_ms();
    if (s == gm.last_step || s < 0)
        return;
    {
        float d = (float)(now - gm.t0);   /* a step's time, measured (it follows the clock, shuffle averaged) */
        float exp = 60000.0f / (fm_maxf(ac_bpm, 20.0f) * (float)gm_per_beat());
        if (d > exp * 0.4f && d < exp * 2.0f)
            gm.step_ms += (d - gm.step_ms) * 0.25f;
        else
            gm.step_ms = exp;
    }
    gm.last_step = s;
    gm.t0 = now;
    gm.abs++;
    if (gm.state == GS_PLAY)
        gm_spawn(gm.abs + GM_AHEAD, (s + GM_AHEAD) % gm_len());
}

static void gm_input(void)
{
    uint32_t keys = plat_keys(), btn = plat_buttons(), down = keys & ~gm.keys, i;
    int32_t e;
    gm.keys = keys;
#ifdef EN_HOST
    if (gm_auto && gm.state == GS_PLAY) {
        int j;
        float pos = gm_pos();
        for (j = 0; j < GM_N; j++)
            if (gm.n[j].st == GN_WAIT && ((float)gm.n[j].at - pos) * gm.step_ms < 12.0f)
                down |= 1u << WHITE_KEY[gm.n[j].lane];
    } else if (gm_auto && gm.state == GS_TITLE) {
        down |= 1u << WHITE_KEY[0];
    }
#endif
    midi_in();                                   /* the clock, the duo, notes in: as ever */
    if ((btn & ~ui.btn) >> B_HOME & 1u) {
        ui.btn = btn;
        ui.btn_used |= 1u << B_HOME;
        gm_close();
        return;
    }
    ui.btn = btn;
    for (i = 0; i < NE; i++) {                   /* the title: KNOB 1 the level, KNOB 2 the length; else unused */
        e = plat_enc((int)i);
        if (!e || gm.state == GS_PLAY || (i != EN_K1 && i != EN_K2))
            continue;
        if (i == EN_K1)
            gm.level = (uint8_t)((gm.level + 3 + (e > 0 ? 1 : -1)) % 3);
        else
            gm.bars = (uint8_t)((gm.bars + 3 + (e > 0 ? 1 : -1)) % 3);
        gm.state = GS_TITLE;
    }
    if (gm.state != GS_PLAY) {
        for (i = 0; i < 27; i++)
            if ((down >> i & 1u) && gm_lane_of_key((int)i) >= 0 &&
                (gm.state == GS_TITLE || plat_ms() - gm.grade_t > 800u)) {
                gm_start();
                return;
            }
        return;
    }
    for (i = 0; i < 27; i++) {
        int lane = (down >> i & 1u) ? gm_lane_of_key((int)i) : -1, j, best = -1;
        float pos, bd = 99.0f;
        if (lane < 0)
            continue;
        pos = gm_pos();
        for (j = 0; j < GM_N; j++)
            if (gm.n[j].st == GN_WAIT && gm.n[j].lane == lane) {
                float d = (float)gm.n[j].at - pos;
                d = d < 0.0f ? -d : d;
                if (d < bd)
                    bd = d, best = j;
            }
        if (best >= 0 && bd * gm.step_ms <= (float)GM_GOOD) {
            gm.n[best].st = GN_HIT;
            gm_judge(bd * gm.step_ms <= (float)GM_PERFECT ? 1 : 2, lane);
        } else {
            gm_heat(-0.02f);                     /* a stray press: a little colder */
        }
    }
}

static void gm_misses(void)
{
    int j, alive = 0;
    float pos = gm_pos(), late = (float)GM_GOOD / gm.step_ms;
    for (j = 0; j < GM_N; j++) {
        if (gm.n[j].st == GN_WAIT && pos - (float)gm.n[j].at > late) {
            gm.n[j].st = GN_MISS;
            gm_judge(3, gm.n[j].lane);
        }
        if ((gm.n[j].st == GN_HIT || gm.n[j].st == GN_MISS) && pos - (float)gm.n[j].at > 2.0f)
            gm.n[j].st = GN_FREE;
        if (gm.n[j].st == GN_WAIT)
            alive = 1;
    }
    if (!alive && gm.abs >= gm.end) {
        gm.state = GS_RESULT;
        gm.grade_t = plat_ms();
        if (gm.score > gm.best[gm.level])
            gm.best[gm.level] = gm.score;
    }
}

/* an acid smiley: its mouth from a frown (0) to a grin (1) */
static void gm_smiley(int32_t cx, int32_t cy, float mood)
{
    int32_t x, r = 15, pass;
    uint16_t yel = RGB(250, 222, 30), ink = RGB(18, 14, 6);
    for (pass = 0; pass < 2; pass++) {          /* a dark ring, then the face: it shows on every theme */
        int32_t rr = pass ? r : r + 2;
        for (x = -rr; x <= rr; x++) {
            int32_t h = 0;
            while ((h + 1) * (h + 1) + x * x <= rr * rr)
                h++;
            cv_rect(cx + x, cy - h, 1, 2 * h + 1, pass ? yel : ink);
        }
    }
    cv_rect(cx - 6, cy - 7, 3, 5, ink);
    cv_rect(cx + 4, cy - 7, 3, 5, ink);
    for (x = -8; x <= 8; x++) {
        float k = (float)(x * x) / 64.0f, bend = (mood - 0.4f) * 2.0f;   /* +: a smile, -: a frown */
        int32_t y = cy + 5 + (int32_t)(bend * (1.0f - k) * 4.0f);
        cv_rect(cx + x, y, 1, 2, ink);
    }
}

static int32_t gm_lane_x(int l) { return 14 + l * 54; }

static void gm_draw_field(void)
{
    int l, j;
    float pos = gm_pos();
    uint32_t now = plat_ms();
    float beat = (pos - (float)(int32_t)pos);
    cv_begin(240, MAIN_H, K_BG);
    for (l = 0; l < GM_LANES; l++) {             /* the lanes, the checks scrolling with the music */
        int32_t x = gm_lane_x(l), y;
        uint16_t c = mix(K_BG, gm_col(l), 3);
        cv_rect(x, 0, 48, MAIN_H, mix(K_BG, K_LINE, 6));
        for (y = -16; y < MAIN_H; y += 16) {
            int32_t yy = y + (int32_t)(beat * 16.0f);
            if (((y / 16) & 1) == (l & 1))
                cv_rect(x, yy < 0 ? 0 : yy, 48, yy < 0 ? 16 + yy : 16, c);
        }
        if (gm.keys && (gm.keys & (1u << WHITE_KEY[l] | 1u << WHITE_KEY[l + 8])))
            cv_rect(x, GM_HIT_Y - 10, 48, 20, mix(K_BG, gm_col(l), 6));
    }
    cv_rect(8, GM_HIT_Y, 224, 2, K_TEXT);         /* the line */
    for (j = 0; j < GM_N; j++) {
        float d;
        int32_t y, x;
        uint16_t c;
        if (gm.n[j].st == GN_FREE || gm.n[j].st == GN_HIT)
            continue;
        d = (float)gm.n[j].at - pos;
        y = GM_HIT_Y - (int32_t)(d * (float)GM_HIT_Y / (float)GM_AHEAD) - 5;
        if (y < -10 || y > MAIN_H)
            continue;
        x = gm_lane_x(gm.n[j].lane);
        c = gm.n[j].st == GN_MISS ? K_DIM : gm_col(gm.n[j].lane);
        cv_round(x + 3, y, 42, 11, 3, c);
        if (gm.n[j].st == GN_WAIT)
            cv_rect(x + 6, y + 2, 36, 2, mix(c, RGB(255, 255, 255), 8));
    }
    if (gm.grade && now - gm.grade_t < 450u) {   /* the judgement, over its lane */
        static const char *const G[4] = {"", "PERFECT", "GOOD", "MISS"};
        int32_t cx = gm_lane_x(gm.grade_lane) + 24;
        cx = cx < 40 ? 40 : cx > 200 ? 200 : cx;
        text_c(cx, GM_HIT_Y - 34, &FONT_S, G[gm.grade], gm.grade == 3 ? K_DIM : gm.grade == 1 ? K_HOT : K_TEXT);
    }
    cv_blit(0, MAIN_Y);
}

static void gm_draw_title(void)
{
    char t[24];
    cv_begin(240, MAIN_H, K_BG);
    gm_smiley(120, 26, 0.9f);
    text_c(120, 48, &FONT_L, "SQUELCH", K_ACC);
    text_c(120, 76, &FONT_XS, gm_what(), K_DIM);
    scpy(t, GM_LEVEL[gm.level]);
    text_c(60, 96, &FONT_S, t, K_TEXT);
    itoa_u(GM_BARS[gm.bars], t);
    scpy(t + strlen(t), " BARS");
    text_c(180, 96, &FONT_S, t, K_TEXT);
    text_c(60, 114, &FONT_XS, "KNOB 1", K_DIM);
    text_c(180, 114, &FONT_XS, "KNOB 2", K_DIM);
    text_c(120, 128, &FONT_XS, blink() ? "A LANE KEY: DROP" : "", K_HOT);
    cv_blit(0, MAIN_Y);
}

static void gm_draw_result(void)
{
    char t[24];
    uint32_t n = (uint32_t)gm.perfect + gm.good + gm.miss, pc = n ? ((uint32_t)gm.perfect * 100u + gm.good * 60u) / n : 0u;
    const char *g = pc >= 95u ? "ACID!" : pc >= 85u ? "SQUELCHY" : pc >= 70u ? "WARM" : pc >= 50u ? "LUKEWARM" : "COLD";
    cv_begin(240, MAIN_H, K_BG);
    gm_smiley(120, 24, (float)pc / 100.0f);
    text_c(120, 46, &FONT_L, g, pc >= 85u ? K_HOT : K_ACC);
    itoa_u(gm.score, t);
    text_c(120, 76, &FONT_B, t, K_TEXT);
    itoa_u(gm.perfect, scpy(t, "PERFECT "));
    text_c(60, 100, &FONT_XS, t, K_TEXT);
    itoa_u(gm.good, scpy(t, "GOOD "));
    text_c(120, 100, &FONT_XS, t, K_TEXT);
    itoa_u(gm.miss, scpy(t, "MISS "));
    text_c(180, 100, &FONT_XS, t, K_DIM);
    itoa_u(gm.top, scpy(t, "TOP COMBO "));
    text_c(120, 114, &FONT_XS, t, K_DIM);
    text_c(120, 128, &FONT_XS, gm.score && gm.score >= gm.best[gm.level] ? "BEST YET" : "A LANE KEY: AGAIN", K_HOT);
    cv_blit(0, MAIN_Y);
}

static void gm_draw_hud(void)
{
    char t[24];
    int l;
    uint32_t h = hash(hash(0x53514Cu, gm.score), (uint32_t)gm.combo | (uint32_t)gm.heat_sent << 16 | (uint32_t)gm.state << 24);
    h = hash(h, (uint32_t)par_get(P_THEME) | (uint32_t)gm.level << 4 | (uint32_t)gm.bars << 6 |
                    (uint32_t)(gm.state == GS_PLAY ? (gm.end - gm.abs) / (4 * gm_per_beat()) : 0) << 8);
    if (h == gm.sig)
        return;
    gm.sig = h;
    cv_begin(240, MAIN_Y, K_BG);                  /* the top: the name, the bars left, the score */
    cv_round(4, 4, 76, 20, 6, K_ACC);
    cv_text(10, 6, &FONT_B, "SQUELCH", K_BG);
    if (gm.state == GS_PLAY) {
        int32_t left = (gm.end - gm.abs + 4 * gm_per_beat() - 1) / (4 * gm_per_beat());
        itoa_u((uint32_t)(left < 0 ? 0 : left), scpy(t, "BARS "));
        cv_text(88, 7, &FONT_XS, t, K_DIM);
    } else {
        itoa_u(gm.best[gm.level], scpy(t, "BEST "));
        cv_text(88, 7, &FONT_XS, t, K_DIM);
    }
    itoa_u(gm.score, t);
    cv_text(234 - text_w(&FONT_B, t), 6, &FONT_B, t, K_TEXT);
    cv_blit(0, 0);
    cv_begin(240, 240 - KNB_Y, K_BG);             /* the bottom: the lanes' names, the heat, the combo */
    for (l = 0; l < GM_LANES; l++)
        text_c(gm_lane_x(l) + 24, 2, &FONT_XS, gm_lane_name(l), gm_col(l));
    cv_text(8, 22, &FONT_XS, "SQUELCH", K_DIM);
    cv_round(8, 40, 170, 12, 4, K_PANEL);
    if (gm.heat_sent)
        cv_round(8, 40, 2 + gm.heat_sent * 168 / 100, 12, 4, gm.heat_sent > 75 ? K_HOT : K_ACC);
    if (gm.combo >= 2) {
        itoa_u(gm.combo, scpy(t, "x"));
        cv_text(8 + 170 - text_w(&FONT_S, t), 20, &FONT_S, t, gm.combo >= 16 ? K_HOT : K_TEXT);
    }
    gm_smiley(210, 40, (float)gm.heat_sent / 100.0f);
    cv_blit(0, KNB_Y);
}

static void gm_leds(void)
{
    uint32_t k = 0;
    int j;
    if (gm.state == GS_PLAY) {
        float pos = gm_pos();
        for (j = 0; j < GM_N; j++)
            if (gm.n[j].st == GN_WAIT) {
                float d = (float)gm.n[j].at - pos;
                if (d < 1.0f && d > -0.5f)
                    k |= 1u << WHITE_KEY[gm.n[j].lane] | 1u << WHITE_KEY[gm.n[j].lane + 8];
            }
    } else if (blink()) {
        for (j = 0; j < GM_LANES; j++)
            k |= 1u << WHITE_KEY[j] | 1u << WHITE_KEY[j + 8];
    }
    plat_glow(1);
    plat_leds(1u << B_HOME | (ac_playing ? 1u << B_PLAY : 0u), k | gm.keys);
}

static void gm_frame(void)
{
    gm_follow();
    gm_input();
    if (!gm.on)
        return;
    if (gm.state == GS_PLAY)
        gm_misses();
    if (gm.state == GS_PLAY)
        gm_draw_field();
    else if (ui.frame % 6u == 0u)
        gm.state == GS_TITLE ? gm_draw_title() : gm_draw_result();
    gm_draw_hud();
    gm_leds();
    ui.frame++;
}

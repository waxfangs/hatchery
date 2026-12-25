/* FIRMSHOP: the parts (see engine.h).
 *
 * How they fit: a BEHAVIOR never makes sound. It moves a few shared things (each note's loudness and
 * octave, bend, heat, cut) and calls poke(). A BODY turns those into sound. HANDS turn knobs and
 * buttons into light, life, character, layers. A FACE watches. So any of them work together.
 * UNDER is a second body, beneath the first: quiet, stirred by heat, and left alone long enough it comes up through the mask. */
#include "engine.h"
#pragma GCC optimize ("no-tree-loop-distribute-patterns")   /* no memset in there */
#define RATE 32000.0f
#define N SHOP_BLOCK
#define MS 0.001f
#define PH 4294967296.0f
#define NOTES 4
#define LAYERS 6
#define CALLS 14
#define FLIES 18
#define DUST 56
#define BITS 20
#define WIRE 1024                               /* samples of wire: down to 32 Hz */

enum { GLOW, SWARM, CREATURES, STATIC, WIRES, GRAINS, EROSION, MAGNET, THROAT, CHAOS, BYTES, SKIN,
       BOWL, MOTOR, MODEM, FOLD, STAIRS, SCAN, RULES, PULSAR, TEAR, ICE, ONEBIT, WHISPER,
       GUT, RUST, SWALLOW, ORRERY, RAIN, TEETH, CHOIR1, FEVER, BONE, NERVE, FOSSIL, TONGUE, MOTH, TIDEWRACK, HALO };
enum { TIDES, SLIPS, COINS, CALL, BREATH, WANDER, HEART, MEMORY };
enum { GARDENER, CONDUCTOR, SCULPTOR, GAMBLER, STRIKER, SLEEPER };
enum { EYE, SEA, SPECKS, SCRIPT, ORBITS, STRATA, CELLS, CRACKS };

typedef struct { float hz, a, vol, v, oct, o, ping; int num, owner, on; uint32_t age; } note_t;
typedef struct { float age, step, attack, hz, glide, fm, ratio, am, amph, level, now; uint32_t p, m; int on; } call_t;
typedef struct { uint32_t p; float y, walk, to, amp; } fly_t;
typedef struct { float y1, y2, b1, b2, g; } reson_t;

typedef struct { float age, step, now, level; uint32_t p, dp; float bite; int on; } bit_t;

static recipe_t R;
static float sine[513];
static note_t note[NOTES];
static uint32_t order, rs, rs2, pokes;
static float light, life, chr, chr_now, bend, bend_to, hand_bend, heat, cut, hush, luck_light, fear, shake, swell;
static float knobA, knobB, cut_now, level, up, up_step, t, slow;
static float layer[LAYERS], detune[FLIES];
static uint8_t layers, held;
static int chord, transpose, scale;
static float glide, dream, dream_len;              /* how fast notes slide; the sleeper's clock */
static int16_t wire[NOTES][WIRE];
static float pluck[NOTES], pluck_n[NOTES], wire_y[NOTES], wire_g[NOTES], sub_a[NOTES];
static uint32_t wire_w, sub_p[NOTES];
static bit_t bits[BITS];
static uint8_t past[128], cell[16][64];
static float past_in, orbit[NOTES];
static float alone, up_now, next_grain, next_hit;           /* seconds since anyone touched it; how far the underside has risen */
static int has(int body) { return R.part[P_BODY] == body || R.under == body + 1; }
static uint8_t script[512];
static float mx[DUST], my[DUST], vx[DUST], vy[DUST];
static int penx, peny;

/* ---- small sums ---- */
static float rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return (float)(rs >> 8) * (1 / 16777216.0f); }
static float rnd2(void) { rs2 = rs2 * 1664525u + 1013904223u; return (float)(rs2 >> 8) * (1 / 16777216.0f); }   /* the face has its own */
static float clamp(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static float exp2f_(float x)
{
    int i = (int)x; if (x < (float)i) i--;
    float f = x - (float)i, r = 1 + f * (0.693147f + f * (0.240227f + f * (0.0555f + f * 0.00968f)));
    for (; i > 0; i--) r *= 2;
    for (; i < 0; i++) r *= 0.5f;
    return r;
}
static float sin1(float x)                                  /* one turn = 1 */
{
    x -= (float)(int)x; if (x < 0) x += 1;
    float a = 2 * x - 1, b = a < 0 ? -a : a, y = 4 * a * (1 - b), c = y < 0 ? -y : y;
    return -(0.225f * (y * c - y) + y);
}
static float jroot(float x) { float r = 0.02f; for (int i = 0; i < 5; i++) r = 0.5f * (r + x / r); return r; }
static float hz_of(int n) { return 440.0f * exp2f_((float)(n - 69) * (1 / 12.0f)); }
static float clip(float x) { return x > 1 ? 1 : x < -1 ? -1 : x * (1.5f - 0.5f * x * x); }
static inline float S(uint32_t p) { uint32_t i = p >> 23; return sine[i] + (sine[i + 1] - sine[i]) * ((float)((p >> 7) & 0xFFFF) * (1 / 65536.0f)); }
static inline uint32_t inc(float hz) { return (uint32_t)(clamp(hz, 4, 9000) * (PH / RATE)); }
static inline float pitch(const note_t *n) { return n->hz * exp2f_(n->o + bend); }
static int sounding(void) { int c = 0; for (int i = 0; i < NOTES; i++) c += note[i].on; return c; }
static int some(void)                                       /* one of the notes that are on, or -1 */
{
    int c = sounding();
    if (!c) return -1;
    c = (int)(rnd() * (float)c);
    for (int i = 0; i < NOTES; i++) if (note[i].on && c-- == 0) return i;
    return -1;
}

/* ================= BODIES ================= */

/* ---- glow: six partials to a note, breathing against each other, and sand underneath ---- */
static uint32_t gp[NOTES][LAYERS + 1];
static float ga[NOTES][LAYERS + 1], sand1, sand2, sand_now;
static void glow(float *b)
{
    static const float P[LAYERS] = {1, 0.5f, 2, 3, 5, 7};
    static const float A[LAYERS] = {1, 0.6f, 0.5f, 0.34f, 0.2f, 0.15f};
    for (int k = 0; k < NOTES; k++) {
        note_t *n = &note[k];
        float a = n->a * n->v * 0.17f;
        if (a < 1e-4f && ga[k][0] < 1e-4f) continue;
        float hz = pitch(n);
        for (int j = 0; j <= LAYERS; j++) {
            int l = j == LAYERS ? 0 : j;
            float tilt = l > 1 ? 0.25f + chr_now * 2.2f + n->ping * 1.6f : 1;
            float breath = 0.7f + 0.3f * sin1(t * (0.05f + 0.023f * (float)j) + detune[(k * 7 + j) % FLIES]);
            float to = a * A[l] * tilt * breath * layer[l] * (j == LAYERS ? 0.8f : 1) * (1 + n->ping * 0.6f);
            float v = ga[k][j], d = (to - v) * (1.0f / N);
            uint32_t p = gp[k][j], dp = inc(hz * P[l] * (j == LAYERS ? 1.0025f + 0.006f * chr_now : 1 + 0.0012f * (detune[j] - 0.5f)));
            for (int i = 0; i < N; i++) { p += dp; v += d; b[i] += v * S(p); }
            gp[k][j] = p; ga[k][j] = v;
        }
    }
    float w = (0.02f + 0.16f * chr_now) * (0.3f + 1.6f * heat) * clamp(level * 6, 0, 1);
    for (int i = 0; i < N; i++) {                           /* grains of sand: mostly nothing, now and then a speck */
        sand_now += (w - sand_now) * 0.002f;
        float r = rnd(), s = r > 0.985f ? (r - 0.9925f) * 130 : 0;
        sand1 += (s - sand1) * 0.4f; sand2 += (sand1 - sand2) * 0.05f;
        b[i] += (sand1 - sand2) * sand_now;
    }
}

/* ---- swarm: eighteen little buzzing things that lose each other and find each other ---- */
static fly_t fly[FLIES];
static void swarm(float *b)
{
    int who[NOTES], c = 0;
    for (int i = 0; i < NOTES; i++) if (note[i].a > 0.002f) who[c++] = i;
    for (int k = 0; k < FLIES; k++) {
        fly_t *f = &fly[k];
        note_t *n = c ? &note[who[k % c]] : &note[0];
        if (rnd() < 0.002f + 0.01f * life) f->to = rnd() * 2 - 1;
        f->walk += (f->to - f->walk) * 0.004f;
        float far = 0.004f + chr_now * chr_now * 0.5f + n->ping * 0.35f + shake * 0.5f;
        float hz = pitch(n) * (k % 3 == 2 ? 2 : k % 6 == 1 ? 0.5f : 1) * exp2f_(f->walk * far);
        float beat = 0.55f + 0.45f * sin1(t * (0.13f + detune[k] * (0.3f + 5 * heat * heat)) + detune[k]);
        float to = c ? n->a * n->v * beat * layer[k % LAYERS] * 0.085f : 0;
        float v = f->amp, d = (to - v) * (1.0f / N), y = f->y;
        float fb = (0.19f + 0.16f * clamp(chr_now + heat * 0.5f, 0, 1)) * PH * 0.5f / 256;
        uint32_t p = f->p, dp = inc(hz);
        for (int i = 0; i < N; i++) { p += dp; v += d; y = 0.5f * (y + S(p + ((uint32_t)(int32_t)(y * fb) << 8))); b[i] += v * y * 1.5f; }
        f->p = p; f->y = y; f->amp = v;
    }
}

/* ---- creatures: short lives. Six kinds, one to a layer ---- */
static call_t calls[CALLS];
static float next_call, bed_a[NOTES];
static uint32_t bed_p[NOTES];
static void hatch(int who, float loud)
{
    static const struct { float x, len, attack, slide, fm, ratio, am, level; } K[LAYERS] = {
        {2, 0.9f, 0.02f, 0, 0.8f, 2, 0, 0.2f},                 /* drip */
        {1, 1.6f, 0.4f, -0.25f, 1.2f, 0.5f, 7, 0.24f},         /* croak */
        {4, 0.22f, 0.15f, 0.9f, 0, 1, 0, 0.17f},               /* bubble */
        {6, 0.5f, 0.1f, -0.2f, 0.6f, 1.5f, 19, 0.13f},         /* cricket */
        {3, 0.7f, 0.3f, 0.5f, 0, 1, 11, 0.16f},                /* bird */
        {0.5f, 2.8f, 0.5f, 0.15f, 1.8f, 1.01f, 0.8f, 0.26f}};  /* something bigger */
    float total = 0, r;
    for (int i = 0; i < LAYERS; i++) total += layer[i];
    if (who < 0 || total < 0.1f) return;
    r = rnd() * total;
    int k = 0;
    while (k < LAYERS - 1 && (r -= layer[k]) > 0) k++;
    call_t *v = 0;
    for (int i = 0; i < CALLS && !v; i++) if (!calls[i].on) v = &calls[i];
    if (!v) return;
    float n = RATE * K[k].len * (0.5f + rnd()) * (1.3f - 0.6f * life) / N, wild = 0.3f + 1.8f * chr_now;
    v->age = 0; v->step = 1 / n; v->attack = K[k].attack;
    v->hz = clamp(pitch(&note[who]) * K[k].x * (rnd() < 0.3f ? 1.5f : 1), 30, 6000);
    v->glide = exp2f_((K[k].slide * wild + (rnd() - 0.5f) * chr_now) / n);
    v->fm = K[k].fm * wild; v->ratio = K[k].ratio; v->am = K[k].am * (0.6f + detune[k] + 0.6f * chr_now); v->amph = 0;
    v->level = K[k].level * loud * (0.6f + 0.4f * rnd()); v->now = 0; v->p = v->m = 0;
    v->on = 1;
}
static void creatures(float *b)
{
    if ((next_call -= MS) < 0) {
        next_call = (0.05f + rnd() * rnd() * 2.4f) / (0.25f + 4 * life * life + 3 * heat);
        int w = some();
        if (w >= 0) hatch(w, clamp(0.25f + note[w].v, 0, 1));
    }
    for (int k = 0; k < NOTES; k++) {                       /* the ground they stand on */
        float to = note[k].a * note[k].v * 0.075f, v = bed_a[k], d = (to - v) * (1.0f / N);
        if (to < 1e-5f && v < 1e-5f) continue;
        uint32_t p = bed_p[k], dp = inc(pitch(&note[k]));
        for (int i = 0; i < N; i++) { p += dp; v += d; b[i] += v * (S(p) + 0.3f * S(p * 2 + 9999)); }
        bed_p[k] = p; bed_a[k] = v;
    }
    for (int k = 0; k < CALLS; k++) {
        call_t *v = &calls[k];
        if (!v->on) continue;
        v->age += v->step;
        float e = 0;
        if (v->age >= 1) v->on = 0;
        else if (v->age < v->attack) { e = v->age / v->attack; e = e * e * (3 - 2 * e); }
        else { e = (1 - v->age) / (1 - v->attack); e *= e; }
        if (v->am > 0) { v->amph += v->am * MS; float m = 0.5f - 0.5f * sin1(v->amph + 0.25f); e *= m; }
        v->hz = clamp(v->hz * v->glide, 20, 8000);
        float a = v->now, d = (e * v->level - a) * (1.0f / N), x = v->fm * e * (PH / 6.28318f / 256);
        uint32_t p = v->p, m = v->m, dp = inc(v->hz), dm = inc(v->hz * v->ratio);
        for (int i = 0; i < N; i++) { p += dp; m += dm; a += d; b[i] += a * S(p + ((uint32_t)(int32_t)(x * S(m)) << 8)); }
        v->p = p; v->m = m; v->now = a;
    }
}

/* ---- static: a radio between stations. Your notes are what's nearly coming through ---- */
static reson_t res[NOTES][3];
static float hiss, hiss_a, data_in, data_a, data_now, spark;
static uint32_t data_p;
static int data_bits, data_n, data_t, data_who;
static void static_(float *b)
{
    static const float X[3] = {1, 2, 5}, L[3] = {1, 0.6f, 0.4f};
    float in[N], any = 0;
    for (int i = 0; i < NOTES; i++) any += note[i].a * note[i].v;
    any = clamp(any, 0, 1);
    float rate = (0.0004f + 0.012f * life * life + 0.02f * heat * heat + spark * 0.03f) * any;
    spark *= 0.985f;
    float ht = layer[4] * any * (0.012f + 0.05f * heat + 0.05f * chr_now);
    for (int i = 0; i < N; i++) {
        float s = rnd() * 2 - 1, c = rnd() < rate ? (rnd() * 2 - 1) * 1.6f : 0;
        hiss += (s - hiss) * 0.3f; hiss_a += (ht - hiss_a) * 0.003f;
        in[i] = s * 0.10f + c * 2;
        b[i] += (s - hiss) * hiss_a + c * layer[3] * 0.30f;
    }
    float ring = 1 - 0.0022f * exp2f_(chr_now * 4.5f);      /* character: from singing wires to loose gravel */
    for (int k = 0; k < NOTES; k++) {
        note_t *n = &note[k];
        float a = n->a * n->v * (1 + n->ping);
        for (int j = 0; j < 3; j++) {
            reson_t *r = &res[k][j];
            float w = clamp(pitch(n) * X[j], 25, 7000) * (1 / RATE), y1 = r->y1, y2 = r->y2;
            r->b1 = 2 * ring * sin1(w + 0.25f); r->b2 = -ring * ring;
            float to = a * L[j] * layer[j] * sin1(w) * 0.17f * jroot(1 - ring), g = r->g, d = (to - g) * (1.0f / N);
            if (to < 1e-6f && g < 1e-6f && y1 * y1 < 1e-9f) { r->y1 = r->y2 = 0; continue; }
            for (int i = 0; i < N; i++) { g += d; float y = in[i] * g * 9 + r->b1 * y1 + r->b2 * y2; y2 = y1; y1 = y; b[i] += y; }
            r->y1 = y1; r->y2 = y2; r->g = g;
        }
    }
    /* a scrap of data: two tones, a dozen bits */
    if (data_n) { if (--data_t <= 0) { data_t = 14 + (int)(26 * (1 - life)); data_bits >>= 1; if (!--data_n) data_a = 0; } }
    else if ((data_in -= MS * (0.4f + 2 * life + 2 * heat)) < 0) {
        data_in = 2 + rnd() * 9; data_who = some();
        if (data_who >= 0) { data_n = 6 + (int)(rnd() * 14); data_bits = (int)(rnd() * 1e6f); data_a = 0.07f; }
    }
    float at = data_a * layer[5] * any;
    if (data_now > 1e-5f || at > 0) {
        uint32_t dp = inc((data_who >= 0 ? pitch(&note[data_who]) : 200) * (data_bits & 1 ? 12 : 8));
        for (int i = 0; i < N; i++) { data_now += (at - data_now) * 0.01f; data_p += dp; b[i] += data_now * S(data_p); }
    }
}

/* ---- wires: four long strings. Plucked by whatever happens, and a bow that hardly touches them ---- */
static float next_pluck;
static void strum(int k, float how) { pluck[k] = how; pluck_n[k] = RATE / clamp(pitch(&note[k]), 33, 3000); }
static void wires(float *b)
{
    if ((next_pluck -= MS) < 0) {                           /* the wind gets at them too */
        next_pluck = (0.3f + 5 * rnd()) / (0.2f + 3 * life * life + heat);
        int k = some();
        if (k >= 0) strum(k, 0.25f + 0.45f * rnd());
    }
    float bright = 0.35f + 0.6f * chr_now, buzz = layer[3] * (0.1f + chr_now);
    for (int k = 0; k < NOTES; k++) {
        note_t *n = &note[k];
        float hz = clamp(pitch(n), 33, 3000), len = RATE / hz - 0.5f * (1 - bright);
        int whole = (int)len;
        float fr = len - (float)whole, keep = 1 - 0.69f / (hz * (0.5f + 3.5f * n->a)), old = wire_y[k], g = wire_g[k];
        float dg = (n->a * (0.35f + 0.65f * n->v) * 0.62f - g) * (1.0f / N), bow = layer[1] * n->a * n->v * (0.0035f + 0.014f * heat);
        float hit = pluck[k] * (0.3f + 0.7f * layer[0]) * 0.55f, left = pluck_n[k];
        int16_t *w = wire[k];
        uint32_t at = wire_w;
        for (int i = 0; i < N; i++, at++) {
            float x0 = w[(at - (uint32_t)whole) & (WIRE - 1)], x1 = w[(at - (uint32_t)whole - 1) & (WIRE - 1)];
            float y = (x0 + (x1 - x0) * fr) * (1 / 32767.0f), in = rnd() * 2 - 1, half = w[(at - (uint32_t)(whole >> 2)) & (WIRE - 1)] * (1 / 32767.0f);
            float z = (y * bright + (1 - bright) * 0.5f * (y + old)) * keep;
            old = y;
            z += in * (left > 0 ? hit : 0) + in * bow; left -= 1;
            z = clamp(z, -0.98f, 0.98f);
            w[at & (WIRE - 1)] = (int16_t)(z * 32767);      /* rounds towards silence */
            g += dg;
            float r = y > 0.12f ? y - 0.12f : 0;            /* a loose fret, only on hard notes */
            b[i] += g * (y - layer[2] * 0.6f * half + buzz * r * 1.5f);
        }
        wire_y[k] = old; wire_g[k] = g; pluck_n[k] = left > 0 ? left : 0;
        float to = g * 0.16f * (0.5f * layer[5] + 0.3f * layer[4]), v = sub_a[k], d = (to - v) * (1.0f / N);
        uint32_t p = sub_p[k], dp = inc(hz * 0.5f);
        for (int i = 0; i < N; i++) { p += dp; v += d; b[i] += v * (S(p) * layer[5] + 0.5f * S(p * 6) * layer[4]); }
        sub_p[k] = p; sub_a[k] = v;
    }
    wire_w += N;
}

/* ---- grains: a cloud of small rounded bits. Character: from long smears to dust ---- */
static void grains(float *b)
{
    static const float X[LAYERS] = {1, 2, 0.5f, 3, 1.5f, 4}, A[LAYERS] = {1, 0.7f, 1.1f, 0.4f, 0.7f, 0.3f};
    spark *= 0.992f;
    if ((next_grain -= MS) < 0) {
        float len = 0.45f * exp2f_(-4.2f * chr_now) * (0.6f + 0.8f * rnd());
        next_grain = len * (0.5f + rnd()) / (3 + 13 * life + 10 * spark);
        int k = some();
        float total = 0, r;
        for (int i = 0; i < LAYERS; i++) total += layer[i] * A[i];
        bit_t *g = 0;
        for (int i = 0; i < BITS && !g; i++) if (!bits[i].on) g = &bits[i];
        if (k >= 0 && g && total > 0.05f) {
            int l = 0;
            r = rnd() * total;
            while (l < LAYERS - 1 && (r -= layer[l] * A[l]) > 0) l++;
            float off = (rnd() - 0.5f) * (0.012f + 0.05f * heat + (rnd() < 0.08f ? shake : 0));
            g->p = 0; g->dp = inc(pitch(&note[k]) * X[l] * exp2f_(off));
            g->age = 0; g->step = MS / len; g->now = 0;
            g->level = (0.03f + note[k].a * note[k].v * (1 + note[k].ping)) * (0.05f + 0.10f * rnd());
            g->bite = rnd() * (0.4f + 2.2f * heat) * (PH / 6.28318f / 256);
            g->on = 1;
        }
    }
    for (int k = 0; k < BITS; k++) {
        bit_t *g = &bits[k];
        if (!g->on) continue;
        g->age += g->step;
        float e = 0;
        if (g->age < 1) { e = 4 * g->age * (1 - g->age); e *= e; } else g->on = 0;
        float v = g->now, d = (e * g->level - v) * (1.0f / N), q = g->bite * e;
        uint32_t p = g->p, dp = g->dp;
        for (int i = 0; i < N; i++) { p += dp; v += d; b[i] += v * S(p + ((uint32_t)(int32_t)(q * S(p * 2)) << 8)); }
        g->p = p; g->now = v;
    }
}

/* ---- erosion: twelve points joined by lines, and every time round chance moves them a little.
 * A touch makes the wave whole again; after that it only wears (after Xenakis's stochastic synthesis) ---- */
#define POINTS 12
static float ea[NOTES][POINTS], ew[NOTES][POINTS], es[NOTES], ex[NOTES], eg[NOTES], ey[NOTES];
static uint8_t ej[NOTES];
static void erosion(float *b)
{
    float rough = 0.02f + 0.45f * chr_now * chr_now + 0.3f * heat * heat, wear = 0.003f + 0.022f * chr_now * (0.4f + heat);
    for (int k = 0; k < NOTES; k++) {
        note_t *n = &note[k];
        float to = n->a * n->v * 0.21f, g = eg[k], d = (to - g) * (1.0f / N);
        if (to < 1e-5f && g < 1e-5f) continue;
        float heal = clamp(n->ping - 0.35f, 0, 1) * 0.3f, x = ex[k], y = ey[k], hz = clamp(pitch(n), 20, 2400) * (1 / RATE);
        int j = ej[k];
        if (es[k] < 0.2f) { es[k] = 1; for (int i = 0; i < POINTS; i++) { ew[k][i] = 1.0f / POINTS; ea[k][i] = 0; } heal = 1; }
        float A = ea[k][j] * layer[j % LAYERS], B = ea[k][(j + 1) % POINTS] * layer[(j + 1) % POINTS % LAYERS], dx = hz * es[k] / ew[k][j];
        for (int i = 0; i < N; i++) {
            x += dx;
            if (x >= 1) {
                x -= 1; if (x > 1) x = 0.5f;
                float a = ea[k][j] + (rnd() - 0.5f) * rough, w = ew[k][j] + (rnd() - 0.5f) * wear;
                a += (sine[j * 512 / POINTS] - a) * heal; w += (1.0f / POINTS - w) * (0.0005f + heal);
                if (a > 1) a = 2 - a;
                if (a < -1) a = -2 - a;
                w = clamp(w, 0.012f, 0.3f);
                es[k] += w - ew[k][j]; ea[k][j] = a; ew[k][j] = w;
                if (++j == POINTS) j = 0;
                A = ea[k][j] * layer[j % LAYERS]; B = ea[k][(j + 1) % POINTS] * layer[(j + 1) % POINTS % LAYERS]; dx = hz * es[k] / ew[k][j];
            }
            g += d;
            y += (A + (B - A) * x - y) * 0.6f;
            b[i] += g * y;
        }
        ex[k] = x; ey[k] = y; ej[k] = (uint8_t)j; eg[k] = g;
    }
}

/* ---- magnet: four tones to a note that would each rather go their own way, and a pull that comes and goes.
 * Held, they're one voice. Let go, they fall apart into beating (Kuramoto's coupled oscillators) ---- */
static uint32_t mp[NOTES][4];
static float mgain[NOTES][4], grip[NOTES], ring_a;
static void magnet(float *b)
{
    float low[N], spread = 0.004f + 0.075f * chr_now * chr_now + 0.03f * shake;
    for (int i = 0; i < N; i++) low[i] = 0;
    for (int k = 0; k < NOTES; k++) {
        note_t *n = &note[k];
        float to = n->a * n->v * 0.075f, hz = pitch(n), sx = 0, sy = 0;
        if (to < 1e-5f && mgain[k][0] < 1e-5f) continue;
        float want = clamp(0.5f + 0.75f * sin1(t * (0.021f + 0.05f * life) * (1 + detune[k]) + detune[k + 4]) - 0.7f * heat + n->ping, 0, 1);
        grip[k] += (want - grip[k]) * 0.002f;
        for (int j = 0; j < 4; j++) { sx += S(mp[k][j] + 0x40000000u); sy += S(mp[k][j]); }
        float pull = grip[k] * grip[k] * (hz * spread * 1.2f + 3) * 0.5f;
        for (int j = 0; j < 4; j++) {
            uint32_t p = mp[k][j];
            float c = S(p + 0x40000000u), s = S(p), way = ((float)j - 1.5f) * 0.66f + (detune[(k * 4 + j) % FLIES] - 0.5f) * 0.7f;
            uint32_t dp = inc(hz * (1 + spread * way) + pull * (sy * c - sx * s));
            float v = mgain[k][j], d = (to * layer[j] - v) * (1.0f / N), h = 0.25f + 0.5f * layer[4] * (1 - grip[k]);
            for (int i = 0; i < N; i++) { p += dp; v += d; float o = v * (S(p) + h * S(p * 2 + p)); b[i] += o; low[i] += o; }
            mp[k][j] = p; mgain[k][j] = v;
        }
    }
    float ra = layer[5] * (0.6f + 5 * heat + 3 * chr_now);  /* when they crowd each other, they growl */
    for (int i = 0; i < N; i++) { ring_a += (ra - ring_a) * 0.002f; b[i] += ring_a * low[i] * low[i]; }
}

/* ---- throat: voices with no words, always about to say something ---- */
static uint32_t tp[NOTES];
static float tf[NOTES][3], tg[NOTES], air[NOTES], say[NOTES];
static uint8_t vowel[NOTES], odd[NOTES];
static void throat(float *b)
{
    static const float V[6][3] = {{730, 1090, 2440}, {500, 850, 2400}, {320, 800, 2250}, {530, 1840, 2480}, {290, 2250, 2950}, {460, 1250, 1700}};
    static const float L[3] = {1, 0.6f, 0.32f};
    for (int k = 0; k < NOTES; k++) {
        note_t *n = &note[k];
        float to = n->a * n->v * 0.30f, g = tg[k], d = (to - g) * (1.0f / N);
        if (to < 1e-5f && g < 1e-5f) continue;
        if ((say[k] -= MS) < 0 || (n->ping > 0.45f && say[k] > 0.25f)) { say[k] = (0.12f + 3.2f * rnd()) * (1.4f - chr_now) * (1.3f - life * 0.8f); vowel[k] = (uint8_t)(rnd() * 5.99f); }
        float hz = clamp(pitch(n), 20, 1500), size = 0.88f + 0.3f * detune[k], move = 0.0025f + 0.02f * chr_now, r[3];
        while (hz > 420) hz *= 0.5f;                        /* throats are only so small */
        hz *= 1 + 0.008f * sin1(t * (4.6f + detune[k])) * clamp(sin1(t * 0.07f + detune[k]), 0, 1);
        for (int j = 0; j < 3; j++) { tf[k][j] += (V[vowel[k]][j] * size - tf[k][j]) * (tf[k][j] < 1 ? 1 : move); r[j] = tf[k][j] / hz; }
        float br = layer[3] * (0.05f + 0.25f * heat + 0.15f * chr_now), croak = layer[5] * clamp(chr_now * 0.8f + heat - 0.35f, 0, 0.8f), hum = 0.35f * layer[4], y = air[k];
        float l0 = L[0] * layer[0], l1 = L[1] * layer[1], l2 = L[2] * layer[2], beat = odd[k] ? 1 - croak : 1;
        uint32_t p = tp[k], dp = inc(hz);
        for (int i = 0; i < N; i++) {
            uint32_t was = p;
            p += dp; g += d;
            if (p < was) { odd[k] ^= 1; beat = odd[k] ? 1 - croak : 1; }
            float x = (float)(p >> 8) * (1 / 16777216.0f), w = (1 - x) * (1 - x) * (x < 0.08f ? x * 12.5f : 1) * beat;
            float q = x * 65536.0f;                         /* each formant starts over with every pulse */
            float o = l0 * S((uint32_t)(q * r[0]) << 16) + l1 * S((uint32_t)(q * r[1]) << 16) + l2 * S((uint32_t)(q * r[2]) << 16);
            y += ((rnd() * 2 - 1) - y) * 0.5f;
            b[i] += g * (w * (o + br * y * 3) + hum * S(p));
        }
        tp[k] = p; tg[k] = g; air[k] = y;
    }
}

/* ---- chaos: two waves that each bend the other. Calm, it's a note. A little more and it's weather ---- */
static uint32_t cp[NOTES], cq[NOTES];
static float cx[NOTES], cy[NOTES], cg[NOTES], cb[NOTES], logi[NOTES], c_in[NOTES];
static void chaos(float *b)
{
    static const float RT[4] = {1.5f, 2, 1.41421f, 0.5f};
    for (int k = 0; k < NOTES; k++) {
        note_t *n = &note[k];
        float to = n->a * n->v * 0.17f, g = cg[k], d = (to - g) * (1.0f / N);
        if (to < 1e-5f && g < 1e-5f) continue;
        if ((c_in[k] -= MS) < 0) {                          /* the logistic map decides how close to the edge */
            c_in[k] = 0.09f + (1.2f - life) * 1.1f * (0.4f + detune[k]);
            float m = logi[k]; if (m < 0.01f || m > 0.99f) m = 0.31f + 0.3f * rnd();
            logi[k] = (3.3f + 0.69f * clamp(chr_now + 0.4f * heat, 0, 1)) * m * (1 - m);
        }
        float want = 0.05f + (0.10f + 0.42f * chr_now) * (layer[4] * logi[k] + 0.5f * (1 - layer[4])) + 0.30f * heat * heat + 0.12f * n->ping;
        cb[k] += (want - cb[k]) * 0.012f;
        float x = cx[k], y = cy[k], q = cb[k] * (PH / 256), l0 = layer[0], l1 = layer[1] * 0.7f, l2 = layer[2] * 0.8f, l3 = layer[3] * 0.5f, rough = 0.5f + 0.5f * layer[5];
        uint32_t p = cp[k], u = cq[k], dp = inc(pitch(n)), du = inc(pitch(n) * RT[(R.seed >> (k * 2)) & 3]);
        for (int i = 0; i < N; i++) {
            p += dp; u += du; g += d;
            x += (S(p + ((uint32_t)(int32_t)(q * y) << 8)) - x) * rough;
            y += (S(u + ((uint32_t)(int32_t)(q * x) << 8)) - y) * rough;
            b[i] += g * (l0 * x + l1 * y + l2 * x * y + l3 * S(p >> 1));
        }
        cp[k] = p; cq[k] = u; cx[k] = x; cy[k] = y; cg[k] = g;
    }
}

/* ---- bytes: a counter goes up, a short sum is done on it, and that's the music ---- */
static uint32_t bt[NOTES];
static float bf[NOTES], bgain[NOTES], by[NOTES], b_in[NOTES];
static uint8_t sum[NOTES];
static void bytes(float *b)
{
    for (int k = 0; k < NOTES; k++) {
        note_t *n = &note[k];
        float to = n->a * n->v * 0.16f, g = bgain[k], d = (to - g) * (1.0f / N);
        if (to < 1e-5f && g < 1e-5f) continue;
        if ((b_in[k] -= MS) < 0 || (n->ping > 0.7f && b_in[k] > 0.6f)) {
            b_in[k] = (0.5f + 7 * rnd()) * (1.3f - life);
            int s = (int)(rnd() * 5.99f);
            for (int i = 0; i < LAYERS && layer[s] < 0.5f; i++) s = (s + 1) % LAYERS;
            sum[k] = (uint8_t)s;
            if (rnd() < 0.3f + 0.4f * chr_now) bt[k] = (uint32_t)(rnd() * 1e6f);
        }
        float f = bf[k], step = clamp(pitch(n), 10, 1200) * (256 / RATE), y = by[k], lp = 0.12f + 0.55f * chr_now + 0.25f * heat, on = clamp(layer[sum[k]] * 1.5f, 0, 1);
        if (lp > 0.95f) lp = 0.95f;
        uint32_t c = bt[k], s = sum[k], sh = 9 - (uint32_t)(chr_now * 3.5f);
        for (int i = 0; i < N; i++) {
            f += step; uint32_t up_ = (uint32_t)f; f -= (float)up_; c += up_; g += d;
            uint32_t v;
            switch (s) {
            case 0: v = c & (c >> (sh - 1)); break;
            case 1: v = c * (1 + ((c >> (sh + 2)) & 3)); break;
            case 2: v = (c ^ (c >> (sh - 2))) + (c >> 1); break;
            case 3: v = (c * 3 & c >> sh) | (c & c >> (sh + 1)); break;
            case 4: v = (c >> 1) * ((c >> (sh + 1) ^ c >> (sh + 3)) & 7); break;
            default: v = (c | c >> (sh + 1)) ^ (c * 2 & c >> (sh - 1));
            }
            y += ((float)(int)(v & 255) * (1 / 127.5f) - 1 - y) * lp;
            b[i] += g * on * y;
        }
        bt[k] = c; bf[k] = f; by[k] = y; bgain[k] = g;
    }
}

/* ---- skin: something stretched, and struck. Character: from drum hide to sheet metal; it tightens when hit ---- */
static reson_t mode[NOTES][LAYERS];
static float hit[NOTES], soft[NOTES];
static void skin(float *b)
{
    static const float D[LAYERS] = {1, 1.594f, 2.136f, 2.653f, 3.156f, 4.06f}, M[LAYERS] = {1, 2.757f, 3.9f, 5.404f, 7.1f, 8.933f};
    if ((next_hit -= MS) < 0) { next_hit = (0.25f + 4 * rnd() * rnd()) / (0.3f + 2.5f * life * life + heat); int k = some(); if (k >= 0) hit[k] = 0.25f + 0.6f * rnd(); }
    float metal = clamp(chr_now * 1.3f - 0.1f, 0, 1);
    for (int k = 0; k < NOTES; k++) {
        note_t *n = &note[k];
        float in[N], brush = n->a * n->v * (0.0025f + 0.02f * heat), h = hit[k] * n->a, q = soft[k];
        if (n->a < 1e-4f && hit[k] < 1e-4f) { for (int j = 0; j < LAYERS; j++) mode[k][j].y1 = mode[k][j].y2 = 0; continue; }
        for (int i = 0; i < N; i++) { float s = rnd() * 2 - 1; q += (s * (h + brush) - q) * 0.45f; in[i] = q; h *= 0.992f; }
        hit[k] *= 0.77f; soft[k] = q;
        float hz = pitch(n) * (1 + 0.10f * n->ping * (1 - metal * 0.7f));
        for (int j = 0; j < LAYERS; j++) {
            reson_t *r = &mode[k][j];
            float f = hz * (D[j] + (M[j] - D[j]) * metal) * (1 + 0.02f * (detune[j] - 0.5f));
            if (f > 9000) f = 9000;
            float w = f * (1 / RATE), T = (0.16f + 2.6f * metal * metal + 0.5f * life) / (1 + 0.35f * (float)j), ring = 1 - 1 / (T * RATE), y1 = r->y1, y2 = r->y2;
            float b1 = 2 * ring * sin1(w + 0.25f), b2 = -ring * ring, gin = sin1(w) * layer[j] * 0.42f / (1 + 0.45f * (float)j), v = 0.35f + 0.65f * n->v;
            for (int i = 0; i < N; i++) { float y = in[i] * gin + b1 * y1 + b2 * y2; y2 = y1; y1 = y; b[i] += y * v; }
            r->y1 = y1; r->y2 = y2;
        }
    }
}

/* ================= the second dozen: a different way of making sound in each =================
 * Everything they remember lives in W, so starting over is one sweep. */
static struct {
    float g[12][NOTES];                                     /* how loud each note is in each of them */
    float bow_e[NOTES][5], bow_a[NOTES][5], beat[NOTES][5], bow_hit[NOTES]; uint32_t bow_p[NOTES][5];
    float turn[NOTES], fire[NOTES], size[NOTES][LAYERS]; uint32_t pipe[NOTES]; uint8_t cyl[NOTES];
    float m_in[NOTES], m_hz[NOTES], m_hz2[NOTES], m_on[NOTES], m_way[NOTES]; uint32_t m_p[NOTES], m_q[NOTES]; int m_t[NOTES]; uint8_t m_mode[NOTES];
    float fold_d[NOTES]; uint32_t f_p[NOTES], f_q[NOTES];
    float st_x[NOTES], st_a[NOTES][5]; uint32_t st_p[NOTES][5];
    float sx[NOTES][32], sv[NOTES][32], s_hit[NOTES]; uint32_t s_p[NOTES];
    uint32_t row[NOTES][2], r_p[NOTES]; float r_in[NOTES], r_y[NOTES]; uint8_t rule[NOTES];
    float pu_e[NOTES], pu_t[NOTES], pu_f[NOTES], pu_y[NOTES]; uint8_t pu_on[NOTES];
    float te_y[NOTES], te_r[NOTES]; uint32_t te_p[NOTES], te_s[NOTES];
    struct { float hz, low, fall, amp, now, die; uint32_t p; } ice[8];
    float ice_in, gr_w[NOTES], gr_to[NOTES], gr_a[NOTES], gr_y[NOTES], ice_n, ice_w; uint32_t gr_p[NOTES];
    float ob_y[NOTES]; uint32_t ob_p[NOTES][3];
    float wh_in[NOTES], wh_e[NOTES], wh_to[NOTES], wh_f[NOTES][2], wh_go[NOTES][2], wh_s[NOTES], wh_n; reson_t wh_r[NOTES][3]; uint32_t wh_p[NOTES];
} W;
#define VOICE(id, gain) note_t *n = &note[k]; float to = n->a * n->v * (gain), g = W.g[id][k], d = (to - g) * (1.0f / N); if (to < 1e-5f && g < 1e-5f) continue;
#define DONE(id) W.g[id][k] = g;

/* bowl: hammered metal, rubbed round the rim. Every overtone is two that don't quite agree */
static void bowl(float *b)
{
    static const float P[5] = {1, 2.71f, 5.15f, 8.2f, 11.9f}, A[5] = {1, 0.62f, 0.38f, 0.22f, 0.13f};
    for (int k = 0; k < NOTES; k++) {
        VOICE(0, 0.2f)
        float rub = (0.25f + 0.55f * heat) * (0.6f + 0.4f * sin1(t * 0.09f + detune[k])), hz = pitch(n);
        for (int j = 0; j < 5; j++) {
            float f = hz * P[j] * (1 + 0.012f * (detune[j + 2] - 0.5f));
            W.bow_e[k][j] += W.bow_hit[k] * (0.4f + chr_now * 0.3f * (float)j) * (1.2f - W.bow_e[k][j]) + (rub * (j < 2 ? 1 : chr_now * 1.6f) - W.bow_e[k][j]) * 0.0009f * (1 + 0.8f * (float)j);
            W.beat[k][j] += MS * (0.23f + 1.1f * detune[(k + j) % FLIES] + 0.4f * (float)j * chr_now); if (W.beat[k][j] > 1) W.beat[k][j] -= 1;
            float want = f > 8000 ? 0 : A[j] * W.bow_e[k][j] * layer[j] * (1 - layer[5] * 0.75f * (0.5f + 0.5f * sin1(W.beat[k][j]))), v = W.bow_a[k][j], dv = (want - v) * (1.0f / N), q = g;
            uint32_t p = W.bow_p[k][j], dp = inc(f);
            for (int i = 0; i < N; i++) { p += dp; v += dv; q += d; b[i] += q * v * S(p); }
            W.bow_p[k][j] = p; W.bow_a[k][j] = v;
        }
        W.bow_hit[k] = 0; g = to;
        DONE(0)
    }
}

/* motor: six pistons to a note, none of them well */
static void motor(float *b)
{
    for (int k = 0; k < NOTES; k++) {
        VOICE(1, 0.24f)
        float hz = pitch(n), c = W.turn[k], e = W.fire[k], dc_ = hz * (0.035f + 0.19f * life * life) * (1 + 0.10f * sin1(t * 0.31f + detune[k]) + 0.5f * heat) * (6 / RATE);
        float die = 1 - (2.2f - 1.2f * chr_now) * hz * (1 / RATE) * 0.28f, dirt = 0.12f + 0.7f * chr_now;
        uint32_t p = W.pipe[k], dp = inc(hz * (1 + 0.2f * n->ping)); int j = W.cyl[k];
        for (int i = 0; i < N; i++) {
            c += dc_;
            if (c >= 1) {
                c -= 1; if (++j >= LAYERS) j = 0;
                if (W.size[k][j] == 0) W.size[k][j] = 0.5f + 0.6f * rnd();
                if (rnd() > 0.04f + 0.2f * heat * chr_now) { e += layer[j] * W.size[k][j]; if (e > 1.4f) e = 1.4f; if (e > 0.9f && rnd() < 0.5f) p = 0; }
            }
            p += dp; e *= die; g += d;
            b[i] += g * e * (S(p) + 0.6f * S(p * 2) + 0.35f * S(p * 5) + dirt * (rnd() * 2 - 1) * e);
        }
        W.turn[k] = c; W.fire[k] = e; W.pipe[k] = p; W.cyl[k] = (uint8_t)j;
        DONE(1)
    }
}

/* modem: machines talking to each other in the night */
static void modem(float *b)
{
    static const float F[8] = {1, 1.2f, 1.3333f, 1.5f, 2, 2.4f, 2.6667f, 3};
    for (int k = 0; k < NOTES; k++) {
        VOICE(2, 0.13f)
        float hz = pitch(n); while (hz < 300) hz *= 2;
        if ((W.m_in[k] -= MS) < 0 || (n->ping > 0.8f && W.m_in[k] > 1)) {
            W.m_in[k] = (0.15f + 2.4f * rnd() * rnd()) * (1.5f - life);
            int m = (int)(rnd() * 5.99f); if (layer[m] < 0.5f) m = 6;
            W.m_mode[k] = (uint8_t)m; W.m_t[k] = 0; W.m_way[k] = (rnd() - 0.5f) * 0.006f;
        }
        int m = W.m_mode[k];
        if (--W.m_t[k] <= 0) {                              /* the next thing it has to say */
            W.m_t[k] = m == 0 ? 1 + (int)(rnd() * 3) : m == 1 ? 70 : m == 2 ? 9 : m == 3 ? 400 : m == 4 ? 22 : 45;
            int a = (int)(rnd() * 7.99f), c = (int)(rnd() * 7.99f);
            W.m_hz[k] = hz * (m == 0 ? (a & 1 ? 2.2f : 2) : m == 5 ? 4 : F[a]) * (m == 2 ? 2 : 1);
            W.m_hz2[k] = m == 1 || m == 3 ? hz * F[c] * 1.41f : 0;
            W.m_on[k] = m == 6 ? 0 : m == 5 || m == 1 ? (W.m_on[k] > 0.5f ? 0 : 1) : 1;
        }
        if (m == 3 || m == 4) W.m_hz[k] *= 1 + W.m_way[k] * (0.3f + chr_now);
        to *= W.m_on[k]; d = (to - g) * (1.0f / N);
        uint32_t p = W.m_p[k], q = W.m_q[k], dp = inc(W.m_hz[k]), dq = W.m_hz2[k] > 0 ? inc(W.m_hz2[k]) : 0;
        float x = (0.1f + 2.2f * chr_now + heat) * (PH / 6.28318f / 256), two = dq ? 0.8f : 0;
        for (int i = 0; i < N; i++) { p += dp; q += dq; g += d; float s = S(q) * two; b[i] += g * (S(p + ((uint32_t)(int32_t)(x * s) << 8)) + s); }
        W.m_p[k] = p; W.m_q[k] = q;
        DONE(2)
    }
}

/* fold: a wave pushed through a gap too small for it, so it bends back over itself */
static void fold(float *b)
{
    for (int k = 0; k < NOTES; k++) {
        VOICE(3, 0.15f)
        float want = 0.10f + chr_now * 0.9f * (0.6f + 0.4f * sin1(t * (0.05f + 0.06f * detune[k]))) + 0.45f * heat * heat + 0.35f * n->ping, dr = W.fold_d[k], dd = (want - dr) * 0.02f * (1.0f / N);
        float hz = pitch(n), lean = layer[3] * 0.22f * sin1(t * 0.071f + detune[k + 5]), h2 = 0.4f * layer[2], two = layer[4] * 0.3f;
        uint32_t p = W.f_p[k], q = W.f_q[k], dp = inc(hz), dq = inc(hz * 1.004f);
        for (int i = 0; i < N; i++) {
            p += dp; q += dq; g += d; dr += dd;
            float x = (S(p) + h2 * S(q * 2)) * dr + lean, y = S((uint32_t)(int32_t)(x * 16777216.0f) << 8);
            y += two * S((uint32_t)(int32_t)((y * dr + lean) * 16777216.0f) << 8);
            b[i] += g * (y * layer[0] + layer[1] * 0.5f * S(p >> 1) + layer[5] * 0.25f * y * S(q * 3));
        }
        W.f_p[k] = p; W.f_q[k] = q; W.fold_d[k] = dr;
        DONE(3)
    }
}

/* stairs: always rising, never arriving (Shepard's tones). Every other note goes down instead */
static void stairs(float *b)
{
    for (int k = 0; k < NOTES; k++) {
        VOICE(4, 0.17f)
        (void)d;
        int down = (k + (int)(R.seed >> 5)) & 1;
        float x = W.st_x[k] + MS * (0.012f + 0.22f * chr_now * chr_now + 0.12f * heat * heat + 0.3f * n->ping * n->ping) * (down ? -1 : 1), hz = pitch(n);
        if (x >= 1) { x -= 1; for (int j = 4; j > 0; j--) { W.st_p[k][j] = W.st_p[k][j - 1]; W.st_a[k][j] = W.st_a[k][j - 1]; } W.st_a[k][0] = 0; }
        if (x < 0) { x += 1; for (int j = 0; j < 4; j++) { W.st_p[k][j] = W.st_p[k][j + 1]; W.st_a[k][j] = W.st_a[k][j + 1]; } W.st_a[k][4] = 0; }
        float base = exp2f_(x - 2) * hz, h = 0.12f + 0.5f * layer[5] * chr_now;
        for (int j = 0; j < 5; j++, base *= 2) {
            float u = ((float)j + x) * 0.2f, w = 4 * u * (1 - u), v = W.st_a[k][j], dv = (w * w * to * layer[j] - v) * (1.0f / N);
            uint32_t p = W.st_p[k][j], dp = inc(base);
            for (int i = 0; i < N; i++) { p += dp; v += dv; b[i] += v * (S(p) + h * S(p * 3)); }
            W.st_p[k][j] = p; W.st_a[k][j] = v;
        }
        W.st_x[k] = x; g = to;
        DONE(4)
    }
}

/* scan: thirty-two weights joined by springs, wobbling slowly. Their shape is read out as the wave (Mathews and Verplank) */
static void scan(float *b)
{
    for (int k = 0; k < NOTES; k++) {
        VOICE(5, 0.26f)
        float *x = W.sx[k], *v = W.sv[k], pull = 0.004f + 0.11f * chr_now * chr_now, home = 0.00012f, hold = 0.9993f - 0.0015f * chr_now, gust = 0.0016f + 0.010f * heat * heat;
        if (W.s_hit[k] > 0) {                               /* struck: a few smooth shapes, one to a button */
            for (int j = 0; j < LAYERS; j++) { float a = W.s_hit[k] * layer[j] * (rnd() - 0.5f) * 1.1f / (1 + 0.35f * (float)j), o = rnd(); for (int i = 0; i < 32; i++) x[i] += a * sin1((float)(i * (j + 1)) * (1 / 32.0f) + o); }
            W.s_hit[k] = 0;
        }
        v[(int)(rnd() * 31.9f)] += (rnd() - 0.5f) * gust * 8;
        float mean = 0;
        for (int i = 0; i < 32; i++) v[i] = (v[i] + pull * (x[(i + 31) & 31] + x[(i + 1) & 31] - 2 * x[i]) - home * x[i]) * hold;
        for (int i = 0; i < 32; i++) { x[i] = clamp(x[i] + v[i], -1.2f, 1.2f); mean += x[i]; }
        mean *= 1 / 32.0f;
        uint32_t p = W.s_p[k], dp = inc(pitch(n));
        for (int i = 0; i < N; i++) {
            p += dp; g += d;
            uint32_t at = p >> 27; float f = (float)((p >> 11) & 0xFFFF) * (1 / 65536.0f), A = x[at], B = x[(at + 1) & 31];
            f = f * f * (3 - 2 * f);
            b[i] += g * (A + (B - A) * f - mean);
        }
        W.s_p[k] = p;
        DONE(5)
    }
}

/* rules: a row of cells, each one deciding by its neighbours what comes next. The row is the wave */
static void rules(float *b)
{
    static const uint8_t RULE[LAYERS] = {30, 110, 90, 150, 105, 73};
    for (int k = 0; k < NOTES; k++) {
        VOICE(6, 0.13f)
        uint32_t *w = W.row[k];
        if (!(w[0] | w[1]) || !(~w[0] | ~w[1]) || n->ping > 0.97f) { w[0] = (uint32_t)(rnd() * 4.2e9f); w[1] = rnd() < 0.5f ? 0 : 1u << (int)(rnd() * 31); }
        if ((W.r_in[k] -= MS) < 0) {
            W.r_in[k] = 0.004f + 1.3f * (1 - chr_now) * (1 - chr_now) * (0.3f + detune[k]) * (1.2f - heat);
            if (rnd() < 0.03f + 0.1f * life) { int r = (int)(rnd() * 5.99f); for (int i = 0; i < LAYERS && layer[r] < 0.5f; i++) r = (r + 1) % LAYERS; W.rule[k] = (uint8_t)r; }
            uint32_t a = w[0], c = w[1], la = a << 1 | c >> 31, lc = c << 1 | a >> 31, ra = a >> 1 | c << 31, rc = c >> 1 | a << 31, x = 0, y = 0, r = RULE[W.rule[k]];
            for (int j = 0; j < 8; j++) if (r >> j & 1) { x |= (j & 4 ? la : ~la) & (j & 2 ? a : ~a) & (j & 1 ? ra : ~ra); y |= (j & 4 ? lc : ~lc) & (j & 2 ? c : ~c) & (j & 1 ? rc : ~rc); }
            w[0] = x; w[1] = y;
        }
        uint32_t p = W.r_p[k], dp = inc(pitch(n)); float y = W.r_y[k], lp = 0.05f + 0.4f * chr_now + 0.2f * heat;
        for (int i = 0; i < N; i++) { p += dp; g += d; y += ((w[p >> 31] >> (p >> 26 & 31) & 1 ? 1.0f : -1.0f) - y) * lp; b[i] += g * y; }
        W.r_p[k] = p; W.r_y[k] = y;
        DONE(6)
    }
}

/* pulsar: beats so fast that they're a note, slowing down until they're beats again (after Curtis Roads) */
static void pulsar(float *b)
{
    static const float M[LAYERS] = {2, 3, 5, 1, 7, 4};
    for (int k = 0; k < NOTES; k++) {
        VOICE(7, 0.32f)
        float hz = pitch(n), deep = 0.5f + 0.5f * sin1(t * (0.017f + 0.05f * life) * (1 + detune[k]) + detune[k + 3]);
        deep = deep * deep * (3 - 2 * deep);
        float rate = hz * exp2f_(-6.5f * deep * (0.35f + 0.65f * chr_now)), e = W.pu_e[k], x = W.pu_t[k], f = W.pu_f[k], y = W.pu_y[k], de = rate * (1 / RATE);
        int on = W.pu_on[k];
        for (int i = 0; i < N; i++) {
            e += de; g += d;
            if (e >= 1) {
                e -= 1; x = 0;
                int j = rnd() < 0.55f ? 0 : (int)(rnd() * 5.99f);
                on = layer[j] > 0.5f && rnd() > 0.35f * chr_now * (1 - deep);
                f = clamp(hz * M[j] * (1 + 0.4f * heat * (rnd() - 0.5f)), 30, 6000) * (1 / RATE);
            }
            float o = 0;
            if (on && x < 3) { float w = 1 - x * 0.33333f; o = w * w * S((uint32_t)(x * 65536) << 16); x += f; }
            y += (o - y) * 0.7f;
            b[i] += g * y;
        }
        W.pu_e[k] = e; W.pu_t[k] = x; W.pu_f[k] = f; W.pu_y[k] = y; W.pu_on[k] = (uint8_t)on;
        DONE(7)
    }
}

/* tear: a wave that keeps being interrupted before it can finish */
static void tear(float *b)
{
    for (int k = 0; k < NOTES; k++) {
        VOICE(8, 0.15f)
        float want = 1.05f + 5.5f * chr_now * (0.5f + 0.5f * sin1(t * (0.04f + 0.09f * detune[k]) + detune[k + 6])) + 3 * n->ping + 2.5f * heat * heat, y = W.te_y[k];
        W.te_r[k] += (want - W.te_r[k]) * 0.01f;
        float hz = pitch(n), r = W.te_r[k] < 1 ? 1 : W.te_r[k], cut_ = 0.02f * chr_now * layer[5], lp = 0.35f + 0.3f * chr_now;
        uint32_t p = W.te_p[k], s = W.te_s[k], dp = inc(hz), ds = inc(hz * r);
        for (int i = 0; i < N; i++) {
            uint32_t was = p; p += dp; s += ds; g += d;
            if (p < was) { s = 0; if (rnd() < cut_) p = (uint32_t)(rnd() * 3e9f); }
            float x = (float)(int32_t)(s ^ 0x80000000u) * (1 / 2147483648.0f), w = 1 - (float)(p >> 8) * (1 / 16777216.0f);
            float o = layer[0] * x * (0.3f + 0.7f * w) + layer[1] * 0.7f * S(s) * w + layer[2] * 0.4f * S(s * 2) * w * w + layer[3] * 0.5f * S(p >> 1);
            y += (o - y) * lp; b[i] += g * (y + layer[4] * 0.5f * (o - y) * w);
        }
        W.te_y[k] = y; W.te_p[k] = p; W.te_s[k] = s;
        DONE(8)
    }
}

/* ice: a frozen lake at night. High sound outruns low through ice, so every crack is a falling chirp */
static void crack_(int k, float how)
{
    for (int i = 0; i < 8; i++) if (W.ice[i].amp < 0.0005f) {
        int small = rnd() < 0.6f - 0.3f * how;
        if (layer[small] < 0.5f) return;
        W.ice[i].hz = (small ? 5200 : 3600) * (0.5f + rnd()); W.ice[i].low = clamp(pitch(&note[k]) * (small ? 4 : 1), 30, 2500);
        W.ice[i].fall = 1 - (small ? 0.09f : 0.014f + 0.03f * rnd()) * (1.4f - chr_now * (0.5f + 0.5f * layer[4])); W.ice[i].amp = (small ? 0.16f : 0.42f) * (0.35f + 0.65f * how) * (0.4f + 0.6f * note[k].v);
        W.ice[i].die = small ? 0.965f : 0.9915f + 0.004f * chr_now; W.ice[i].p = 0; W.ice[i].now = 0;
        return;
    }
}
static void ice(float *b)
{
    float all = 0;
    for (int k = 0; k < NOTES; k++) all += note[k].a * note[k].v;
    if ((W.ice_in -= MS) < 0) { W.ice_in = (0.02f + 2.6f * rnd() * rnd() * rnd()) / (0.25f + 2.5f * life * life + 1.5f * heat); int k = some(); if (k >= 0) crack_(k, rnd()); }
    for (int j = 0; j < 8; j++) {
        if (W.ice[j].amp < 0.0005f && W.ice[j].now < 0.0005f) continue;
        W.ice[j].hz = W.ice[j].low + (W.ice[j].hz - W.ice[j].low) * W.ice[j].fall; W.ice[j].amp *= W.ice[j].die;
        if (W.ice[j].amp < 0.0005f) W.ice[j].amp = 0;
        float v = W.ice[j].now, dv = (W.ice[j].amp - v) * (1.0f / N); uint32_t p = W.ice[j].p, dp = inc(W.ice[j].hz);
        for (int i = 0; i < N; i++) { p += dp; v += dv; b[i] += v * S(p); }
        W.ice[j].p = p; W.ice[j].now = v;
    }
    for (int k = 0; k < NOTES; k++) {                       /* and the whole sheet leans */
        VOICE(9, 0.13f)
        if (rnd() < 0.0016f) W.gr_to[k] = rnd() * 2 - 1;
        W.gr_w[k] += (W.gr_to[k] - W.gr_w[k]) * 0.0012f;
        W.gr_a[k] += ((W.gr_w[k] - W.gr_to[k]) * (W.gr_w[k] - W.gr_to[k]) - W.gr_a[k]) * 0.004f;     /* it only groans while it moves */
        float loud = 0.35f + 1.4f * clamp(W.gr_a[k], 0, 1), y = W.gr_y[k], fb = (0.12f + 0.2f * chr_now) * PH / 512;
        uint32_t p = W.gr_p[k], dp = inc(pitch(n) * 0.5f * exp2f_(W.gr_w[k] * (0.05f + 0.35f * chr_now)));
        for (int i = 0; i < N; i++) { p += dp; g += d; y = 0.5f * (y + S(p + ((uint32_t)(int32_t)(y * fb) << 8))); b[i] += g * loud * (layer[2] * y * 1.6f + layer[3] * 0.4f * S(p * 3)); }
        W.gr_p[k] = p; W.gr_y[k] = y;
        DONE(9)
    }
    float nw = layer[5] * clamp(all, 0, 1) * (0.02f + 0.08f * heat);
    for (int i = 0; i < N; i++) { W.ice_w += (nw - W.ice_w) * 0.001f; W.ice_n += (rnd() * 2 - 1 - W.ice_n) * 0.06f; b[i] += W.ice_n * W.ice_w; }
}

/* one bit: only ever on or off, three of them arguing, and somehow it's a choir */
static void onebit(float *b)
{
    static const float RT[4] = {2, 1.5f, 3, 1.3333f};
    for (int k = 0; k < NOTES; k++) {
        VOICE(10, 0.105f)
        float hz = pitch(n), y = W.ob_y[k], lp = 0.16f + 0.5f * chr_now + 0.2f * heat, slow_ = 0.02f + 0.3f * life;
        uint32_t *p = W.ob_p[k], a = p[0], c = p[1], e = p[2], da = inc(hz), dc_ = inc(hz * (1 + 0.0016f + 0.02f * chr_now * chr_now)), de = inc(hz * RT[(R.seed >> (k + 9)) & 3]);
        uint32_t w[3];
        for (int j = 0; j < 3; j++) w[j] = layer[j] < 0.5f ? 0 : (uint32_t)((0.5f + 0.42f * layer[3] * sin1(t * slow_ * (0.5f + detune[k * 3 + j]) + detune[j])) * 4.29e9f * (j == 2 ? 0.2f + 0.6f * chr_now + 0.2f * n->ping : 1));
        float sub = layer[4] * 0.5f, rough = layer[5] * 0.8f * heat;
        for (int i = 0; i < N; i++) {
            a += da; c += dc_; e += de; g += d;
            int bit = (a < w[0]) ^ (c < w[1]) ^ (e < w[2]);
            if (rough > 0.3f && ((a >> 27) & (e >> 26) & 7) == 7) bit ^= 1;
            y += ((bit ? 1.0f : -1.0f) - y) * lp;
            b[i] += g * (y + sub * S(a >> 1));
        }
        p[0] = a; p[1] = c; p[2] = e; W.ob_y[k] = y;
        DONE(10)
    }
}

/* whisper: people talking in the next room. You can nearly make it out */
static void whisper(float *b)
{
    static const int16_t V[8][2] = {{700, 1150}, {420, 2050}, {320, 850}, {560, 1750}, {280, 2300}, {480, 1300}, {620, 1000}, {380, 1600}};
    float in[N];
    for (int i = 0; i < N; i++) in[i] = rnd() * 2 - 1;
    for (int k = 0; k < NOTES; k++) {
        VOICE(11, 1)
        if ((W.wh_in[k] -= MS) < 0) {
            float quick = (layer[5] > 0.5f ? 1 : 2.2f) * (1.35f - 0.8f * life);
            if (W.wh_to[k] > 0.2f || rnd() < 0.25f) { W.wh_to[k] = rnd() < 0.7f ? 0.06f : 0; W.wh_in[k] = (rnd() < 0.16f ? 0.4f + 1.8f * rnd() : 0.03f + 0.08f * rnd()) * quick; W.wh_s[k] = rnd() < 0.4f ? 1 : 0; }
            else { int v = (int)(rnd() * 7.99f); W.wh_go[k][0] = V[v][0]; W.wh_go[k][1] = V[v][1]; W.wh_to[k] = 0.5f + 0.5f * rnd(); W.wh_in[k] = (0.06f + 0.17f * rnd()) * quick; W.wh_s[k] = 0; }
        }
        W.wh_e[k] += (W.wh_to[k] - W.wh_e[k]) * 0.035f;
        float hz = pitch(n), e = W.wh_e[k], hush_ = 0.11f * layer[2] * W.wh_s[k] * (1 - e), hum = layer[3] * (0.03f + 0.09f * e) , y = W.wh_n;
        for (int j = 0; j < 3; j++) {                       /* two for the mouth, and one that's your note, haunting it */
            reson_t *r = &W.wh_r[k][j];
            if (j < 2) W.wh_f[k][j] += (W.wh_go[k][j] * (0.85f + 0.35f * detune[k]) - W.wh_f[k][j]) * 0.02f;
            float w = clamp(j < 2 ? W.wh_f[k][j] : hz * 2, 40, 5000) * (1 / RATE), ring = j < 2 ? 0.982f - 0.02f * chr_now : 0.9982f, y1 = r->y1, y2 = r->y2;
            float b1 = 2 * ring * sin1(w + 0.25f), b2 = -ring * ring, gin = sin1(w) * (j == 0 ? 0.10f * layer[0] : j == 1 ? 0.075f * layer[1] : 0.022f * layer[4]) * (0.05f + e), q = r->g, dq = (gin * to - q) * (1.0f / N);
            for (int i = 0; i < N; i++) { q += dq; float o = in[i] * q + b1 * y1 + b2 * y2; y2 = y1; y1 = o; b[i] += o; }
            r->y1 = y1; r->y2 = y2; r->g = q;
        }
        uint32_t p = W.wh_p[k], dp = inc(hz);
        for (int i = 0; i < N; i++) { g += d; p += dp; y += (in[i] - y) * 0.5f; b[i] += g * (hush_ * (in[i] - y) + hum * S(p)); }
        W.wh_p[k] = p; W.wh_n = y;
        DONE(11)
    }
}

/* ================= fifteen more. All they remember is in V: keep it small, memory is the tight one ================= */
typedef struct { float x, y; } rotor_t;                     /* a point going round and dying away: kick it and it rings */
static struct {
    float g[15][NOTES]; uint8_t j[15][NOTES];               /* loudness, and "you were just poked" (0..255) */
    float gu_c[NOTES], gu_f[NOTES], gu_to[NOTES], gu_a[NOTES], gu_b[NOTES]; uint32_t gu_p[NOTES];
    float ru_x[NOTES], ru_v[NOTES], ru_s[NOTES], ru_h[NOTES], ru_in[NOTES];
    float sw[NOTES][32], sw_m[NOTES]; uint32_t sw_p[NOTES];
    float ox[NOTES], oy[NOTES], ou[NOTES], ov[NOTES]; uint32_t op[NOTES];
    rotor_t drop[12], cell_[8], shell[6];
    float te_t[NOTES], te_n[NOTES], te_f[NOTES]; rotor_t te_r[NOTES];
    uint32_t ch_p[NOTES][3]; float ch_o[NOTES][3], ch_to[NOTES][3];
    float fe_in[NOTES], fe_o[NOTES], fe_e[NOTES], fe_m[NOTES]; uint32_t fe_p[NOTES]; uint8_t fe_s[NOTES];
    float bo_in[NOTES], bo_e[NOTES], bo_n[NOTES]; uint32_t bo_p[NOTES]; uint8_t bo_s[NOTES];
    float nv[24]; uint8_t rest_[24];
    uint32_t fo_p[NOTES]; float fo_t;
    float to_in, to_a, to_n, to_f[3], to_go[3], to_hz, to_bend, to_y; reson_t to_r[3]; uint32_t to_p; int to_who; uint8_t to_word, to_syl, to_len, to_left, to_part;
    float mo_w[NOTES], mo_y[NOTES], mo_e[NOTES], mo_in[NOTES]; uint32_t mo_p[NOTES], mo_q[NOTES];
    float ti_t, ti_e, ti_n, ti_y, ti_f[6];
    float ha_e[NOTES], ha_d[NOTES]; uint32_t ha_p[NOTES], ha_q[NOTES];
} V;
#define VOICE2(id, gain) note_t *n = &note[k]; float to = n->a * n->v * (gain), g = V.g[id][k], d = (to - g) * (1.0f / N); if (to < 1e-5f && g < 1e-5f) continue;
#define POKED(id) (V.j[id][k] * (1 / 255.0f))
static void turn_(rotor_t *r, float hz, float seconds, float gain, float *b)
{
    float x = r->x, y = r->y;
    if (x * x + y * y < 1e-10f) { r->x = r->y = 0; return; }
    float w = clamp(hz, 20, 9000) * (1 / RATE), keep = 1 - 1 / (seconds * RATE), s = sin1(w) * keep, c = sin1(w + 0.25f) * keep;
    for (int i = 0; i < N; i++) { float z = x * c - y * s; y = x * s + y * c; x = z; b[i] += x * gain; }
    r->x = x; r->y = y;
}
static float everyone(void) { float a = 0; for (int k = 0; k < NOTES; k++) a += note[k].a * note[k].v; return clamp(a, 0, 1); }
static uint32_t word_(uint32_t a, uint32_t b) { uint32_t h = (R.seed ^ a * 374761393u) + b * 668265263u; h = (h ^ h >> 13) * 1274126177u; return h ^ h >> 16; }

/* gut: lumps pushed down a wet tube. A slow uneven pulse, through a hole that keeps changing size */
static void gut(float *b)
{
    for (int k = 0; k < NOTES; k++) {
        VOICE2(0, 0.5f)
        float hz = pitch(n);
        if (rnd() < 0.004f + 0.012f * life || V.j[0][k]) V.gu_to[k] = rnd() < 0.35f ? 0 : 0.25f + 0.75f * rnd();
        V.j[0][k] = 0;
        V.gu_f[k] += (V.gu_to[k] - V.gu_f[k]) * (V.gu_to[k] > V.gu_f[k] ? 0.028f : 0.010f);
        float f = clamp(hz * (1 + (7 + 14 * chr_now) * V.gu_f[k] * V.gu_f[k]), 30, 3500) * (6.28318f / RATE), q = 0.34f - 0.22f * chr_now, lo = V.gu_a[k], bp = V.gu_b[k], c = V.gu_c[k];
        float lump = (7 + 26 * life) * (0.6f + detune[k]) * (0.4f + V.gu_f[k]) / RATE, wet = 0.10f * layer[3], sub = 0.35f * layer[1];
        uint32_t p = V.gu_p[k], dp = inc(hz * 0.5f);
        for (int i = 0; i < N; i++) {
            c += lump; p += dp; g += d;
            if (c >= 1) c -= 1 + 0.5f * rnd();
            float x = c > 0 && c < 0.35f ? c * (0.35f - c) * 26 * layer[0] : 0, in = x + 0.4f * layer[2] * S(p * 2) + wet * (rnd() - 0.5f);
            lo += f * bp; bp += f * (in - lo - q * bp);
            b[i] += g * (bp * (0.5f + 0.4f * layer[4]) + sub * S(p) * V.gu_f[k]);
        }
        V.gu_a[k] = clamp(lo, -4, 4); V.gu_b[k] = clamp(bp, -4, 4); V.gu_c[k] = c; V.gu_p[k] = p; V.g[0][k] = g;
    }
}

/* rust: a weight on a spring, dragged by something that grips, then lets go. Real friction, worked out as it happens */
static void rust(float *b)
{
    for (int k = 0; k < NOTES; k++) {
        VOICE2(1, 0.20f)
        if ((V.ru_in[k] -= MS) < 0) { V.ru_in[k] = (0.15f + 3 * rnd() * rnd()) * (1.4f - life); V.ru_s[k] = rnd() < 0.2f ? 0 : 0.25f + 0.75f * rnd(); V.ru_h[k] = rnd() < 0.5f + 0.4f * (1 - chr_now) ? 1 : 1 + 0.5f * (float)(int)(rnd() * 4); }
        float w = clamp(pitch(n) * V.ru_h[k], 25, 3500) * (6.28318f / RATE), x = V.ru_x[k], v = V.ru_v[k], belt = V.ru_s[k] * (0.35f + 0.4f * heat + 0.5f * n->ping), grip = w * (0.35f + 3.2f * chr_now * chr_now + heat), dry = 0.10f + 0.5f * chr_now;
        for (int i = 0; i < N; i++) {
            float r = belt * (1 + dry * (rnd() - 0.5f)) - v, f = r * 7 / (1 + 40 * r * r);
            v += grip * f - w * x - w * 0.05f * v; x += w * v; g += d;
            if (x > 1.5f) x = 1.5f;
            if (x < -1.5f) x = -1.5f;
            b[i] += g * (layer[0] * 0.6f * x + layer[1] * 0.9f * v + layer[2] * 0.25f * f * r);
        }
        V.ru_x[k] = x; V.ru_v[k] = clamp(v, -2, 2); V.g[1][k] = g;
    }
}

/* swallow: a wave that reads itself at double speed and writes that back, until there's nothing left but its own tail */
static void swallow(float *b)
{
    for (int k = 0; k < NOTES; k++) {
        VOICE2(2, 0.21f)
        float *w = V.sw[k], m = (0.0008f + 0.03f * chr_now * chr_now) * (0.5f + life + 2 * heat), e = 0, first = w[0];
        for (int i = 0; i < 32; i++) e += w[i] * w[i];
        if (e < 0.5f || V.j[2][k] > 200) for (int i = 0; i < 32; i++) w[i] = (0.9f * sin1((float)i * (1 / 32.0f)) + layer[1] * 0.3f * sin1((float)i * (3 / 32.0f) + detune[k]) + layer[2] * 0.2f * sin1((float)i * (5 / 32.0f))) * 0.9f + 0.1f * w[i];
        else for (int i = 0; i < 32; i++) { float z = i == 16 ? first : w[(i * 2) & 31]; w[i] += (z * (i & 1 ? 1 : -1) - w[i]) * m; }
        V.j[2][k] = 0;
        uint32_t p = V.sw_p[k], dp = inc(pitch(n));
        float o = layer[0], u = layer[3] * 0.35f;
        for (int i = 0; i < N; i++) {
            p += dp; g += d;
            uint32_t at = p >> 27; float f = (float)((p >> 11) & 0xFFFF) * (1 / 65536.0f);
            b[i] += g * (o * (w[at] + (w[(at + 1) & 31] - w[at]) * f) + u * S(p >> 1));
        }
        V.sw_p[k] = p; V.g[2][k] = g;
    }
}

/* orrery: every note is a planet. They really do pull on each other, and what passes close bends what it passes */
static void orrery(float *b)
{
    float dt = MS * (0.25f + 1.6f * life);
    for (int k = 0; k < NOTES; k++) {
        if (V.ox[k] == 0 && V.oy[k] == 0) { float r = 0.6f + 0.35f * (float)k, a = detune[k]; V.ox[k] = r * sin1(a); V.oy[k] = r * sin1(a + 0.25f); float s = jroot(1 / r); V.ou[k] = V.oy[k] / r * s; V.ov[k] = -V.ox[k] / r * s; }
        float x = V.ox[k], y = V.oy[k], r2 = x * x + y * y + 0.05f, r = jroot(r2), ax = -x / (r2 * r), ay = -y / (r2 * r);
        for (int j = 0; j < NOTES; j++) if (j != k) { float X = V.ox[j] - x, Y = V.oy[j] - y, q = X * X + Y * Y + 0.06f, m = 0.10f * note[j].a / (q * jroot(q)); ax += X * m; ay += Y * m; }
        if (r2 > 5) { ax -= x * 0.4f; ay -= y * 0.4f; V.ou[k] *= 0.9995f; V.ov[k] *= 0.9995f; }
        V.ou[k] = clamp(V.ou[k] + ax * dt, -3, 3); V.ov[k] = clamp(V.ov[k] + ay * dt, -3, 3); V.ox[k] += V.ou[k] * dt; V.oy[k] += V.ov[k] * dt;
    }
    for (int k = 0; k < NOTES; k++) {
        VOICE2(3, 0.17f)
        int near_ = k; float best = 99;
        for (int j = 0; j < NOTES; j++) if (j != k && note[j].a > 0.05f) { float X = V.ox[j] - V.ox[k], Y = V.oy[j] - V.oy[k], q = X * X + Y * Y; if (q < best) { best = q; near_ = j; } }
        float away = V.ox[k] - 2.2f, dist = jroot(away * away + V.oy[k] * V.oy[k] + 0.1f), vel = (away * V.ou[k] + V.oy[k] * V.ov[k]) / dist;
        float hz = pitch(n) * (1 - vel * (0.012f + 0.14f * chr_now)), loud = clamp(2.0f / dist, 0.55f, 1.5f), x = (0.02f + (0.10f + 0.5f * chr_now) / (0.25f + 2 * best) * (near_ != k)) * (PH / 256) * (0.5f + heat);
        uint32_t p = V.op[k], dp = inc(hz), q = V.op[near_], dq = inc(pitch(&note[near_]));
        x = clamp(x, 0, 0.9f * PH / 256);
        for (int i = 0; i < N; i++) { p += dp; q += dq; g += d; uint32_t f = (uint32_t)(int32_t)(x * S(q)) << 8; b[i] += g * loud * (layer[0] * S(p + f) + layer[1] * 0.35f * S(p * 2 + f) + layer[2] * 0.4f * S(p >> 1) + layer[3] * 0.2f * S(p * 3 + f * 2)); }
        V.op[k] = p; V.g[3][k] = g;
    }
}

/* rain: each drop only nudges something that was already waiting to ring */
static void rain(float *b)
{
    static const float X[3] = {2, 4, 6};
    float all = everyone(), rate = all * (0.012f + 0.7f * life * life + 0.8f * heat * heat) * (0.6f + 0.5f * sin1(t * 0.031f));
    for (int i = 0; i < 4; i++) if (rnd() < rate) {
        int k = some(), j = (int)(rnd() * 2.99f);
        if (k >= 0 && layer[j] > 0.5f) V.drop[k * 3 + j].y += (0.12f + 0.5f * rnd() * rnd()) * (1 - 0.65f * clamp(rate, 0, 1)) * (rnd() < 0.5f ? -1 : 1) * note[k].a * (0.3f + 0.7f * note[k].v);
    }
    for (int k = 0; k < NOTES; k++) {
        if (V.j[4][k]) { V.drop[k * 3].y += 0.8f * POKED(4); V.j[4][k] = 0; }
        for (int j = 0; j < 3; j++) turn_(&V.drop[k * 3 + j], pitch(&note[k]) * X[j] * (1 + 0.02f * (detune[k * 3 + j] - 0.5f)), (0.012f + 0.30f * (1 - chr_now) * (1 - chr_now)) / (1 + 0.5f * (float)j), 0.22f, b);
    }
    float air_ = all * layer[4] * (0.004f + 0.03f * chr_now);
    for (int i = 0; i < N; i++) b[i] += (rnd() - 0.5f) * air_;
}

/* teeth: chatter. The gaps are all wrong, then less wrong, and when they agree there's a note */
static void teeth(float *b)
{
    for (int k = 0; k < NOTES; k++) {
        VOICE2(5, 1.9f)
        float calm = 0.5f + 0.5f * sin1(t * (0.03f + 0.07f * life) * (1 + detune[k]) + detune[k + 1]), wrong = clamp((1 - calm) * (0.3f + 1.5f * chr_now) + heat * 0.4f - 0.25f, 0, 1.6f), hz = pitch(n);
        float x = V.te_t[k], next = V.te_n[k], in[N];
        for (int i = 0; i < N; i++) {
            in[i] = 0; x += 1;
            if (x >= next) { x = 0; next = RATE / clamp(hz, 20, 3000) * (1 + wrong * (rnd() * 5 - 0.6f)); if (rnd() > 0.2f * wrong) in[i] = 0.5f + 0.5f * rnd() * wrong + 0.3f * (1 - wrong); V.te_f[k] = 1 + wrong * (rnd() - 0.3f); if (next < 4) next = 4; }
        }
        V.te_t[k] = x; V.te_n[k] = next;
        float w = clamp((1500 + 1900 * detune[k] * layer[1] + 1200 * chr_now) * V.te_f[k], 300, 7000) * (1 / RATE), s = sin1(w) * 0.90f, c = sin1(w + 0.25f) * 0.90f;
        rotor_t r = V.te_r[k];
        for (int i = 0; i < N; i++) { r.y += in[i]; float z = r.x * c - r.y * s; r.y = r.x * s + r.y * c; r.x = z; g += d; b[i] += g * (r.x * layer[0] + in[i] * layer[2] * 0.4f); }
        V.te_r[k] = r; V.g[5][k] = g;
    }
}

/* choir of one: the same person, three times a note, and each of them a little wrong. Now and then one is very wrong, and notices */
static void choir(float *b)
{
    static const float FORM[4] = {620, 480, 760, 540};
    for (int k = 0; k < NOTES; k++) {
        VOICE2(6, 0.10f)
        float hz = clamp(pitch(n), 40, 1500);
        int h = (int)(FORM[(k + (int)(t * 0.13f)) & 3] / hz + 0.5f), h2 = (int)(2500 / hz + 0.5f); if (h < 1) h = 1; if (h2 < 2) h2 = 2;
        float same = sin1(t * (4.9f + 0.4f * detune[k])) * 0.006f * clamp(0.3f + sin1(t * 0.11f + detune[k]), 0, 1);
        for (int j = 0; j < 3; j++) {
            if (rnd() < 0.00035f * (0.4f + 4 * chr_now)) V.ch_to[k][j] = rnd() < 0.4f ? (rnd() < 0.5f ? -1 : 1) * (0.083f + 0.083f * (float)(int)(rnd() * 2 * chr_now)) : (rnd() - 0.5f) * (0.008f + 0.035f * chr_now);
            if (rnd() < 0.0014f && (V.ch_to[k][j] > 0.05f || V.ch_to[k][j] < -0.05f)) V.ch_to[k][j] = (rnd() - 0.5f) * 0.01f;
            V.ch_o[k][j] += (V.ch_to[k][j] - V.ch_o[k][j]) * 0.007f;
            uint32_t p = V.ch_p[k][j], dp = inc(hz * exp2f_(V.ch_o[k][j] + same * (0.7f + 0.3f * (float)j)));
            float a = layer[j], x = (0.10f + 0.10f * chr_now + 0.12f * n->ping) * (PH / 256), hi = layer[3] * (0.06f + 0.10f * heat), low = layer[4] * 0.7f, gg = g;
            for (int i = 0; i < N; i++) { p += dp; gg += d; uint32_t f = (uint32_t)(int32_t)(x * S(p)) << 8; b[i] += gg * a * (S(p * (uint32_t)h + f) + low * S(p + f) + hi * S(p * (uint32_t)h2 + f)); }
            V.ch_p[k][j] = p;
        }
        V.g[6][k] = to;
    }
}

static const int8_t PENTA[5] = {0, 3, 5, 7, 10};
/* fever: a small tune, and it's melting. Each time through it sags further, then cools and starts again (phase distortion) */
static void fever(float *b)
{
    for (int k = 0; k < NOTES; k++) {
        VOICE2(7, 0.21f)
        float m = V.fe_m[k];
        if ((V.fe_in[k] -= MS) < 0) {
            V.fe_in[k] = (0.75f - 0.6f * life) * (float)(1 + (word_(7, V.fe_s[k] & 7u) & 1)) * (k & 1 ? 1.5f : 1) * (1 + 0.8f * m);
            V.fe_s[k]++; V.fe_e[k] = 1;
            m += 0.02f + 0.06f * chr_now; if (m > 1) m = 0;
        }
        uint32_t s = V.fe_s[k] & 7u;
        float goal = (float)PENTA[(int)(word_(3, s) % 5u)] * (1 / 12.0f) + (word_(5, s) % 4u == 0 ? 1 : 0) - m * m * (0.25f + 0.9f * detune[k]);
        V.fe_o[k] += (goal - V.fe_o[k]) * (0.05f * (1 - m) * (1 - m) + 0.0012f); V.fe_e[k] *= 0.9985f + 0.0013f * m;
        float hz = pitch(n) * exp2f_(V.fe_o[k]) * (1 + 0.02f * m * sin1(t * 5.3f)), e = V.fe_e[k], at = 0.5f - 0.46f * clamp(e * (0.35f + 0.6f * chr_now) + 0.3f * heat, 0, 1), up_ = 0.5f / at, dn = 0.5f / (1 - at), u = layer[2] * 0.4f, o = layer[1] * 0.35f;
        uint32_t p = V.fe_p[k], dp = inc(hz);
        for (int i = 0; i < N; i++) {
            p += dp; g += d;
            float x = (float)(p >> 8) * (1 / 16777216.0f), y = x < at ? x * up_ : 0.5f + (x - at) * dn;
            uint32_t q = (uint32_t)(y * 65535.0f) << 16;
            b[i] += g * (0.12f + e) * (layer[0] * S(q + 0x40000000u) + o * S(q * 2) + u * S(p >> 1));
        }
        V.fe_p[k] = p; V.fe_m[k] = m; V.g[7][k] = g;
    }
}

/* bone: hollow and dry. Each note taps its own lopsided pattern, and the harder the knock the squarer the sound */
static void bone(float *b)
{
    for (int k = 0; k < NOTES; k++) {
        VOICE2(8, 0.34f)
        int len = 5 + (int)(word_(11, (uint32_t)k) % 6u), hits = 2 + (int)(word_(12, (uint32_t)k) % 3u);
        if ((V.bo_in[k] -= MS) < 0) {
            V.bo_in[k] = (0.30f - 0.235f * life) * (1 + 0.08f * (rnd() - 0.5f));
            if (++V.bo_s[k] >= len) V.bo_s[k] = 0;
            if ((V.bo_s[k] * hits) % len < hits && rnd() > 0.12f) { V.bo_e[k] = 0.45f + 0.55f * rnd(); V.bo_n[k] = 1; V.bo_p[k] = 0; }
        }
        if (V.j[8][k]) { V.bo_e[k] = 0.4f + 0.7f * POKED(8); V.bo_n[k] = 1; V.bo_p[k] = 0; V.j[8][k] = 0; }
        float e = V.bo_e[k], c = V.bo_n[k], hz = clamp(pitch(n) * 2, 60, 2600), die = 1 - (14 + 34 * chr_now) / RATE, crack = 1 - 420 / RATE, hard = 1 + (2 + 7 * chr_now + 3 * heat);
        uint32_t p = V.bo_p[k], dp = inc(hz * (1 + 0.5f * c * layer[2]));
        for (int i = 0; i < N; i++) {
            p += dp; e *= die; c *= crack; g += d;
            float x = S(p) * hard * e, y = x > 1 ? 1 : x < -1 ? -1 : x * (1.5f - 0.5f * x * x);
            b[i] += g * (y * e * layer[0] + layer[1] * 0.35f * e * e * S(p * 3 + (p >> 2)) + layer[3] * 0.5f * c * c * e * (rnd() - 0.5f));
        }
        V.bo_e[k] = e; V.bo_n[k] = c; V.bo_p[k] = p; V.g[8][k] = g;
    }
}

/* nerve: twenty-four cells in a ring. Each fills up, fires, and sets off its neighbours. Thoughts go round */
static void nerve(float *b)
{
    static const float X[8] = {1, 2, 3, 1.5f, 4, 2.5f, 6, 5};
    float all = everyone(), feed = 0.0004f + 0.006f * life * life + 0.004f * heat, link = 0.22f + 0.5f * chr_now;
    int who[NOTES], c = 0;
    for (int k = 0; k < NOTES; k++) { if (note[k].a > 0.01f) who[c++] = k; if (V.j[9][k]) { V.nv[(k * 6 + (int)(rnd() * 5)) % 24] += 1.2f; V.j[9][k] = 0; } }
    for (int i = 0; i < 24; i++) {
        if (V.rest_[i]) { V.rest_[i]--; continue; }
        V.nv[i] += feed * (0.4f + detune[i % FLIES]) * (rnd() + 0.5f) - V.nv[i] * 0.0006f;
        if (V.nv[i] < 1) continue;
        V.nv[i] = 0; V.rest_[i] = (uint8_t)(38 + (i * 7) % 23);
        V.nv[(i + 1) % 24] += link * (0.6f + 0.8f * rnd()); V.nv[(i + 23) % 24] += link * 0.6f; V.nv[(i * 7 + 3) % 24] += link * 0.5f;
        if (layer[i % LAYERS] > 0.5f) V.cell_[i & 7].y += (0.35f + 0.3f * rnd()) * all;
    }
    for (int j = 0; j < 8 && c; j++) turn_(&V.cell_[j], pitch(&note[who[j % c]]) * X[j], 0.05f + 0.35f * (1 - chr_now) / (1 + 0.3f * (float)j), 0.24f / (1 + 0.12f * (float)j), b);
}

/* fossil: it is moving. You'd have to sit with it for minutes to be sure (built from Walsh's square steps, not sines) */
static void fossil(float *b)
{
    V.fo_t += MS * (0.12f + 1.6f * chr_now * chr_now + 0.5f * heat); if (V.fo_t > 4000) V.fo_t -= 4000;
    for (int k = 0; k < NOTES; k++) {
        VOICE2(10, 0.24f)
        static const uint8_t SEQ[8] = {16, 24, 8, 12, 4, 6, 2, 3};
        float w[33], a[8];
        for (int j = 0; j < 8; j++) { float s = sin1(V.fo_t * (0.0045f + 0.0031f * (float)j) + detune[(k * 3 + j) % FLIES]); a[j] = (j ? s * s * s : 0.5f + 0.2f * s) * (j < 2 ? 1 : layer[j - 2]) / (1 + 0.22f * (float)j); }
        for (int i = 0; i < 32; i++) { w[i] = 0; for (int j = 0; j < 8; j++) { uint32_t q = (uint32_t)i & SEQ[j]; q ^= q >> 4; q ^= q >> 2; q ^= q >> 1; w[i] += q & 1 ? -a[j] : a[j]; } }
        w[32] = w[0];
        uint32_t p = V.fo_p[k], dp = inc(pitch(n) * 0.5f);
        for (int i = 0; i < N; i++) { p += dp; g += d; uint32_t at = p >> 27; float f = (float)((p >> 11) & 0xFFFF) * (1 / 65536.0f); f = f * f * (3 - 2 * f); b[i] += g * (w[at] + (w[at + 1] - w[at]) * f); }
        V.fo_p[k] = p; V.g[10][k] = g;
    }
}

/* tongue: a language nobody has spoken for ten thousand years. It has about twenty words, always the same ones, and you'll start to know them */
static void tongue(float *b)
{
    float all = everyone();
    if ((V.to_in -= MS) < 0) {
        float pace = 1.45f - 0.85f * life;
        if (V.to_part == 0) {                               /* the start of a syllable: a consonant, or a pause between words */
            if (V.to_syl >= V.to_len) {
                V.to_syl = 0; V.to_part = 0; V.to_a = 0; V.to_n = 0;
                if (!V.to_left) { V.to_left = (uint8_t)(3 + (int)(rnd() * 5)); V.to_who = some(); V.to_in = (0.7f + 1.8f * rnd()) * pace; }     /* somebody else's turn */
                else { V.to_left--; V.to_in = (0.05f + 0.14f * rnd()) * pace; }
                V.to_word = (uint8_t)(rnd() * rnd() * 21); V.to_len = (uint8_t)(1 + word_(21, V.to_word) % 4u);
            } else {
                uint32_t c = word_(22 + V.to_syl, V.to_word) % 6u;
                V.to_a = c == 2 ? 0.45f : 0; V.to_n = c == 1 || c == 4 ? 0.5f : 0; V.to_in = (c == 0 ? 0.012f : 0.045f + 0.03f * (float)(c & 1)) * pace;
                if (c == 3 && layer[4] > 0.5f) V.to_r[1].y1 += 0.7f * all;   /* a click of the tongue */
                if (c == 2) V.to_go[0] = 260;
                V.to_part = 1;
            }
        } else {
            uint32_t h = word_(40 + V.to_syl, V.to_word);
            static const int16_t F[6][3] = {{740, 1250, 2500}, {300, 2200, 2900}, {340, 780, 2300}, {520, 1800, 2500}, {480, 900, 2450}, {400, 1500, 2100}};
            int v = (int)(h % 6u);
            for (int j = 0; j < 3; j++) V.to_go[j] = F[v][j];
            V.to_bend = ((float)(h >> 8 & 3) - 1.2f) * (0.10f + 0.22f * chr_now);   /* tones matter in it */
            V.to_a = 1; V.to_n = (h >> 12 & 7) == 0 ? 0.25f : 0.02f; V.to_in = (0.07f + 0.05f * (float)(h >> 16 & 3)) * pace; V.to_part = 0; V.to_syl++;
        }
    }
    int k = V.to_who; if (k < 0 || k >= NOTES || !note[k].on) { k = some(); V.to_who = k; }
    if (k < 0) k = 0;
    float hz = clamp(pitch(&note[k]), 25, 900); while (hz > 260) hz *= 0.5f;
    V.to_hz += (hz * exp2f_(V.to_bend) - V.to_hz) * (V.to_hz < 1 ? 1 : 0.018f);
    float in[N], y = V.to_y, want = V.to_a * all, a = V.g[11][0], da = (want - a) * 0.03f, nn = V.g[11][1], croak = layer[3] * (0.1f + heat);
    uint32_t p = V.to_p, dp = inc(V.to_hz * (1 + croak * 0.12f * (rnd() - 0.5f)));
    a += da; nn += (V.to_n * all * layer[5] - nn) * 0.12f;
    for (int i = 0; i < N; i++) { p += dp; float x = (float)(p >> 8) * (1 / 16777216.0f), s = x < 0.6f ? x * (0.6f - x) * 11 - 0.4f : -0.4f; y += (s - y) * 0.5f; in[i] = a * y + nn * (rnd() - 0.5f); }
    V.to_y = y; V.to_p = p; V.g[11][0] = a; V.g[11][1] = nn;
    static const float G[3] = {0.95f, 0.75f, 0.45f};
    for (int j = 0; j < 3; j++) {
        reson_t *r = &V.to_r[j];
        V.to_f[j] += (V.to_go[j] * (0.85f + 0.3f * detune[k]) - V.to_f[j]) * (V.to_f[j] < 1 ? 1 : 0.035f);
        float w = clamp(V.to_f[j], 100, 5000) * (1 / RATE), ring = 0.988f - 0.006f * (float)j, y1 = r->y1, y2 = r->y2, b1 = 2 * ring * sin1(w + 0.25f), b2 = -ring * ring, gi = sin1(w) * G[j] * layer[j] * 0.07f;
        for (int i = 0; i < N; i++) { float o = in[i] * gi + b1 * y1 + b2 * y2; y2 = y1; y1 = o; b[i] += o; }
        r->y1 = y1; r->y2 = y2;
    }
}

/* moth: soft wings against a lampshade, and the shade answers a little */
static void moth(float *b)
{
    for (int k = 0; k < NOTES; k++) {
        VOICE2(12, 0.5f)
        if ((V.mo_in[k] -= MS) < 0) { V.mo_in[k] = (0.1f + 1.8f * rnd() * rnd()) * (1.4f - life); V.mo_e[k] = rnd() < 0.35f ? 0.05f : 0.4f + 0.6f * rnd(); }
        if (V.j[12][k]) { V.mo_e[k] = 1.2f; V.j[12][k] = 0; }
        V.mo_w[k] += (V.mo_e[k] - V.mo_w[k]) * 0.012f;
        float fly_ = V.mo_w[k], wing = 17 + 22 * fly_ + 45 * chr_now * chr_now + 6 * detune[k], y = V.mo_y[k], soft_ = 0.05f + 0.30f * chr_now, glass = (0.16f + 0.25f * n->ping) * layer[1], body_ = 0.4f * layer[2];
        uint32_t p = V.mo_p[k], q = V.mo_q[k], dp = inc(wing), dq = inc(pitch(n));
        for (int i = 0; i < N; i++) {
            p += dp; q += dq; g += d;
            float x = 1 - (float)(p >> 8) * (1 / 16777216.0f), f = x * x * x * (x > 0.93f ? (1 - x) * 14.3f : 1);     /* a hard down, a slow up */
            y += ((rnd() * 2 - 1) - y) * soft_;
            b[i] += g * f * fly_ * (layer[0] * y * 1.8f + glass * 2.2f * S(q * 3) + body_ * S(q)) + g * 0.05f * layer[3] * S(q * 2) * fly_;
        }
        V.mo_p[k] = p; V.mo_q[k] = q; V.mo_y[k] = y; V.g[12][k] = g;
    }
}

/* tidewrack: the wave comes up, turns, and drags the shells back with it. They only knock while they're moving (after Perry Cook's shakers) */
static void tidewrack(float *b)
{
    float all = everyone();
    V.ti_t += MS / (13 - 8 * life); if (V.ti_t > 1) V.ti_t -= 1;
    float x = V.ti_t, in_ = x < 0.3f ? x * 3.33f : x < 0.42f ? 1 : x < 0.5f ? (0.5f - x) * 12 : 0, drag = x > 0.42f && x < 0.92f ? sin1((x - 0.42f) * 1) : 0;
    V.ti_e += (drag + 0.12f * heat - V.ti_e) * 0.01f;
    for (int k = 0; k < NOTES; k++) if (V.j[13][k]) { V.ti_e += 0.8f * POKED(13); V.j[13][k] = 0; }
    float knock = V.ti_e * V.ti_e * (0.25f + 0.65f * chr_now) * all;
    for (int i = 0; i < 3; i++) if (rnd() < knock) { int j = (int)(rnd() * 5.99f); if (layer[j] > 0.5f) { V.shell[j].y += (0.15f + 0.6f * rnd() * rnd()) * V.ti_e * all; V.ti_f[j] = 0.9f + 0.25f * rnd(); } }
    int w = some(); if (w < 0) w = 0;
    for (int j = 0; j < 6; j++) { int k = j % NOTES; if (note[k].a < 0.05f) k = 0; turn_(&V.shell[j], pitch(&note[k]) * (float)(4 + 3 * j) * (V.ti_f[j] < 0.5f ? 1 : V.ti_f[j]), 0.006f + 0.03f * (1 - chr_now), 0.5f, b); }
    float water = all * (0.03f + 0.34f * in_ * in_ + 0.10f * V.ti_e), c = 0.03f + 0.16f * in_ + 0.05f * V.ti_e, a = V.ti_n, y = V.ti_y;
    for (int i = 0; i < N; i++) { a += (water - a) * 0.0006f; y += ((rnd() * 2 - 1) - y) * c; b[i] += y * a * 1.4f; }
    V.ti_n = a; V.ti_y = y;
}

/* halo: your ears, after something very loud. Two high tones, and the low one you hear between them isn't there */
static void halo(float *b)
{
    for (int k = 0; k < NOTES; k++) {
        VOICE2(14, 0.115f)
        if (V.j[14][k] > 90) V.ha_e[k] = 0;                 /* the bang itself is only a gap */
        V.j[14][k] = 0;
        V.ha_e[k] += (1 - V.ha_e[k]) * (0.0004f + 0.0022f * life); V.ha_d[k] += (chr_now + 0.6f * heat - V.ha_d[k]) * 0.004f;
        float hz = pitch(n), high = clamp(hz * (float)(int)(750 / hz + 3 * detune[k] + 2), 600, 2600), e = V.ha_e[k], drop_ = 1 + 0.03f * (1 - e), ear = (0.6f + 2.2f * V.ha_d[k]) * layer[2], h0 = layer[0] * 0.7f, h1 = layer[1] * 0.7f, breathe_ = 1 + 0.25f * layer[3] * sin1(t * (0.19f + 0.2f * detune[k]));
        uint32_t p = V.ha_p[k], q = V.ha_q[k], dp = inc(high * drop_), dq = inc((high + hz) * drop_ + 0.6f * detune[k + 2]);
        for (int i = 0; i < N; i++) { p += dp; q += dq; g += d; float s = S(p) * h0 + S(q) * h1; b[i] += g * e * breathe_ * (s * 0.20f + ear * s * s + ear * 0.4f * s * s * s); }
        V.ha_p[k] = p; V.ha_q[k] = q; V.g[14][k] = g;
    }
}

/* ================= BEHAVIORS ================= */
static void poke(int k, float how)                          /* something happens to note k */
{
    if (k < 0 || !note[k].on) return;
    pokes++;
    note[k].ping = clamp(note[k].ping + how, 0, 1);
    if (has(CREATURES)) hatch(k, 0.5f + 0.5f * how);
    if (has(SKIN)) hit[k] = 0.4f + 0.8f * how;
    for (int i = 0; i < 15; i++) V.j[i][k] = (uint8_t)(clamp(how, 0, 1) * 255);
    if (has(BOWL)) W.bow_hit[k] = 0.3f + 0.7f * how;
    if (has(SCAN)) W.s_hit[k] = 0.35f + 0.65f * how;
    if (has(ICE)) crack_(k, how);
    if (has(WIRES)) strum(k, 0.4f + 0.6f * how);
    if (has(STATIC) || has(GRAINS)) spark = clamp(spark + how, 0, 1.5f);
}
static float timer, act;                                    /* act: how far into whatever is going on */
static int step, steps, answering, rhythm[6];
static void tides(void)
{
    static const float T[NOTES] = {1 / 11.0f, 1 / 17.0f, 1 / 7.3f, 1 / 23.0f};
    float speed = 0.35f + 1.9f * life;
    slow += MS * speed;
    for (int i = 0; i < NOTES; i++) {
        float s = sin1(slow * T[i] + detune[i]), was = note[i].vol;
        note[i].vol = 0.52f + 0.48f * s;
        if (was <= 0.98f && note[i].vol > 0.98f) poke(i, 0.4f);
    }
    float m = sin1(slow * (1 / 31.0f));
    heat = 0.4f + 0.35f * m; cut = 0.9f * m + 0.3f * sin1(slow * (1 / 13.0f)); bend_to = 0.006f * m;
}
static void slips(void)                                     /* holds perfectly still, until it doesn't */
{
    for (int i = 0; i < NOTES; i++) note[i].vol = 0.85f;
    if (act > 0) {
        act -= MS / (1.2f + 2.4f * (1 - life));
        float s = act > 0.8f ? (1 - act) * 5 : act * 1.25f;                 /* falls quickly, climbs back */
        bend_to = -s * (0.08f + 0.5f * life); cut = -1.7f * s; heat = 0.2f + 0.8f * s;
        if (rnd() < 0.006f * s) poke(some(), 0.3f);
        if (act <= 0) { act = 0; bend_to = 0; poke(some(), 0.8f); }
    } else {
        heat = 0.2f; cut = 0; bend_to = 0;
        if ((timer -= MS) < 0) { timer = (3 + 16 * rnd()) * (1.35f - life); if (sounding()) { act = 1; poke(some(), 0.6f); } }
    }
}
static void coins(void)                                     /* three coins for every note, every beat */
{
    if ((timer -= MS) < 0) {
        timer = (1.5f - 1.32f * life) * (rnd() < 0.2f ? 0.5f : 1);
        int heads = 0;
        for (int i = 0; i < NOTES; i++) {
            int c = (rnd() < 0.5f) + (rnd() < 0.5f) + (rnd() < 0.5f);
            note[i].vol = c >= 2 ? 1 : c == 1 ? 0.3f : 0;
            if (c == 3) note[i].oct = 1; else if (c == 0) note[i].oct = rnd() < 0.3f ? -1 : 0; else if (rnd() < 0.4f) note[i].oct = 0;
            if (c >= 2) { poke(i, c == 3 ? 0.9f : 0.5f); heads++; }
        }
        heat = 0.15f + 0.2f * (float)heads; cut = (rnd() - 0.4f) * 1.4f;
    }
    bend_to = 0;
}
static void call(void)                                      /* says something short, waits, something else replies */
{
    if ((timer -= MS) >= 0) return;
    float unit = 0.42f - 0.31f * life;
    if (!steps || step >= steps) {
        if (!answering && steps) { answering = 1; timer = unit * 3; }
        else {
            answering = 0; timer = unit * (5 + 9 * rnd());
            steps = 2 + (int)(rnd() * 4);
            for (int i = 0; i < 6; i++) rhythm[i] = rnd() < 0.5f ? 1 : rnd() < 0.6f ? 2 : 3;
        }
        step = 0; heat = 0.15f; cut = answering ? -0.9f : 0.3f;
        for (int i = 0; i < NOTES; i++) note[i].vol = 0.1f;
        return;
    }
    int k = some();
    for (int i = 0; i < NOTES; i++) note[i].vol = i == k ? (answering ? 0.7f : 1) : 0.1f;
    if (k >= 0) { note[k].oct = answering ? (rnd() < 0.5f ? 0.58496f : 1) : 0; poke(k, 0.8f); }
    timer = unit * (float)rhythm[step++]; heat = 0.5f;
}

static void breath(void)                                    /* in, hold, out, and a wait before the next */
{
    timer += MS / (11 - 8.5f * life);
    if (timer >= 1) { timer -= 1; act = 0.8f + 0.4f * rnd(); }
    float x = timer < 0.36f ? timer / 0.36f : timer < 0.46f ? 1 : timer < 0.86f ? (0.86f - timer) * 2.5f : 0;
    x = x * x * (3 - 2 * x) * (act > 0 ? act : 1);
    if (!step && x > 0.2f) { step = 1; poke(some(), 0.5f); }
    if (timer > 0.9f) step = 0;
    for (int i = 0; i < NOTES; i++) note[i].vol = clamp(0.04f + x, 0, 1);
    heat = 0.1f + 0.5f * x; cut = -1.3f + 1.7f * x; bend_to = -0.02f * (1 - x);
}
static void wander(void)                                    /* one note at a time strolls to a friendly place, and home again */
{
    static const float TO[6] = {0, 0, 0.58496f, -0.41504f, 0.32193f, 1};
    for (int i = 0; i < NOTES; i++) note[i].vol = 0.55f + 0.4f * sin1(t * 0.037f + detune[i]);
    glide = 0.0008f + 0.004f * life; heat = 0.3f; cut = 0.5f * sin1(t * 0.021f); bend_to = 0;
    if ((timer -= MS) < 0) {
        timer = (1.5f + 7 * rnd()) * (1.35f - life);
        int k = some();
        if (k >= 0) { note[k].oct = TO[(int)(rnd() * 6)]; poke(k, 0.35f); }
    }
}

static void heart(void)                                     /* two beats and a wait. It quickens, and now and then it misses */
{
    timer += MS / (2.4f - 1.95f * life + 0.25f * sin1(t * 0.043f));
    if (timer >= 1) { timer -= 1; step = rnd() < 0.09f ? 2 : 0; steps = some(); }
    if (step == 0) { step = 1; act = 1; heat = 0.65f; poke(steps, 0.9f); }
    if (step == 1 && timer > 0.27f) { step = 2; act = 0.75f; poke(some(), 0.6f); }
    act *= 0.9972f; heat += (0.1f - heat) * 0.003f;
    for (int i = 0; i < NOTES; i++) note[i].vol = clamp(0.07f + act, 0, 1);
    cut = -0.9f + 1.5f * act; bend_to = 0;
}
static uint8_t tune_n[8], tune_o[8], tune_g[8];
static void memory(void)                                    /* the same few notes round and round, misremembered a little each time */
{
    if ((timer -= MS) >= 0) return;
    static const float O[4] = {0, 1, 0.58496f, -1};
    if (!steps) { steps = 5 + (int)(rnd() * 3.9f); for (int i = 0; i < 8; i++) { tune_n[i] = (uint8_t)(rnd() * 3.99f); tune_o[i] = rnd() < 0.7f ? 0 : (uint8_t)(rnd() * 3.99f); tune_g[i] = (uint8_t)(1 + rnd() * 2.99f); } }
    if (step >= steps) {
        int i = (int)(rnd() * 7.99f), w = (int)(rnd() * 3);
        if (w == 0) tune_n[i] = (uint8_t)(rnd() * 3.99f); else if (w == 1) tune_o[i] = (uint8_t)(rnd() * 3.99f); else tune_g[i] = (uint8_t)(1 + rnd() * 2.99f);
        step = 0;
    }
    int c = sounding(), k = -1;
    if (c) { c = tune_n[step] % c; for (int i = 0; i < NOTES; i++) if (note[i].on && c-- == 0) k = i; }
    for (int i = 0; i < NOTES; i++) note[i].vol = i == k ? 1 : 0.16f;
    if (k >= 0) { note[k].oct = O[tune_o[step]]; poke(k, 0.7f); }
    heat = 0.2f + 0.05f * (float)step; cut = 0.5f - 0.12f * (float)step; bend_to = 0;
    timer = (0.44f - 0.33f * life) * (float)tune_g[step++];
}

/* ================= HANDS ================= */
static const int8_t SCALE[4][5] = {{0, 2, 5, 7, 9}, {0, 3, 5, 7, 10}, {0, 1, 5, 7, 8}, {0, 2, 6, 7, 11}};
static void lift(int owner) { for (int i = 0; i < NOTES; i++) if (note[i].on && note[i].owner == owner) note[i].on = 0; }
static int is_on(int owner) { for (int i = 0; i < NOTES; i++) if (note[i].on && note[i].owner == owner) return 1; return 0; }
static void plant(int num, int owner)
{
    int at = 0;
    for (int i = 1; i < NOTES; i++) if (note[i].on < note[at].on || (note[i].on == note[at].on && note[i].age < note[at].age)) at = i;
    note_t *n = &note[at];
    num += transpose;
    if (num < 24) num = 24;
    if (num > 96) num = 96;
    n->num = num; n->hz = hz_of(num); n->owner = owner; n->a *= 0.3f; n->oct = n->o = 0; n->age = ++order; n->on = 1;
    poke(at, 0.5f);
}
static void reroll(int i)                                   /* note i goes somewhere else in the scale */
{
    note[i].num = 41 + transpose + SCALE[scale][(int)(rnd() * 5)] + 12 * (int)(rnd() * 2.6f);
    note[i].hz = hz_of(note[i].num); note[i].a *= 0.4f;
    poke(i, 0.6f);
}
void shop_note(int num, int down)
{
    alone = 0;
    static const int8_t C[7][2] = {{0, 0}, {7, 12}, {3, 10}, {5, 7}, {4, 11}, {2, 7}, {-12, 7}};
    if (R.part[P_HANDS] == CONDUCTOR) {
        if (!down) { lift(num); return; }
        if (is_on(num)) return;
        plant(num, num);
        for (int i = 0; i < 2 && chord; i++) plant(num + C[chord][i], num);
    } else if (down) { if (is_on(num)) lift(num); else plant(num, num); }
}
void shop_midi(int num, int down)
{
    if (R.part[P_HANDS] == CONDUCTOR) shop_note(num, down);
    else if (!down) lift(num + 256);
    else if (!is_on(num + 256)) plant(num, num + 256);
}
void shop_knobs(float a, float b)
{
    float m = a + b - knobA - knobB;
    if (m > 0.004f || m < -0.004f) alone = 0;
    knobA = clamp(a, 0, 1); knobB = clamp(b, 0, 1);
    switch (R.part[P_HANDS]) {
    case STRIKER: light = knobA; chr = knobB; break;
    default: light = knobA; life = knobB; break;
    case CONDUCTOR: light = knobA; swell = knobB; life = 0.25f + 0.6f * knobB; break;
    case SCULPTOR: chr = knobA; { float d = knobB - 0.5f; hand_bend = d > 0.04f ? (d - 0.04f) * 2.17f : d < -0.04f ? (d + 0.04f) * 2.17f : 0; } break;
    }
}
void shop_turn(int s)
{
    alone = 0;
    switch (R.part[P_HANDS]) {
    case GARDENER: chr = clamp(chr + 0.08f * (float)s, 0, 1); break;
    case STRIKER: life = clamp(life + 0.06f * (float)s, 0, 1); break;
    case SLEEPER: dream_len = clamp(dream_len * exp2f_(-0.25f * (float)s), 3, 120); if (dream > dream_len) dream = dream_len; break;
    case CONDUCTOR:
        if (transpose + s < -24 || transpose + s > 24) break;
        transpose += s;
        for (int i = 0; i < NOTES; i++) if (note[i].on) { note[i].num += s; note[i].hz = hz_of(note[i].num); }
        break;
    case SCULPTOR: light = clamp(light + 0.05f * (float)s, 0, 1); break;
    case GAMBLER: scale = (scale + (s > 0 ? 1 : 3)) & 3; for (int i = 0; i < NOTES; i++) if (note[i].on) reroll(i); break;
    }
}
void shop_press(void)
{
    alone = 0;
    switch (R.part[P_HANDS]) {
    case CONDUCTOR: for (int i = 0; i < NOTES; i++) note[i].on = 0; transpose = 0; break;
    case GAMBLER:                                           /* everything at once, and it always ends up with company */
        for (int i = 0; i < NOTES; i++) { if (!note[i].on && i < 3) { note[i].on = 1; note[i].owner = -1 - i; note[i].age = ++order; } if (note[i].on) reroll(i); }
        chr = rnd(); luck_light = (rnd() - 0.5f) * 3; layers = (uint8_t)(1 + (int)(rnd() * 63)); break;
    case SLEEPER: dream = 0; for (int i = 0; i < NOTES; i++) if (note[i].on) reroll(i); scale = (scale + 1) & 3; break;
    default: fear = 1;                                      /* startled: silence, then it creeps back */
    }
}
void shop_button(int w, int down)
{
    uint8_t bit = (uint8_t)(1u << w);
    int h = R.part[P_HANDS];
    alone = 0;
    if (down) held |= bit; else held &= (uint8_t)~bit;
    if (h == SCULPTOR) { if (down && w == 3) { shake = 1; for (int i = 0; i < NOTES; i++) poke(i, 1); } return; }
    if (h == STRIKER) {                                     /* four notes, everything, and a hand laid flat */
        if (!down) return;
        if (w < 4) { int c = sounding(), i = 0; if (!c) return; c = w % c; for (; i < NOTES; i++) if (note[i].on && c-- == 0) break; note[i].v = 1; poke(i, 1); }
        if (w == 4) { shake = 0.4f; for (int i = 0; i < NOTES; i++) { note[i].v = 1; poke(i, 1); } }
        return;
    }
    if (down) return;                                       /* the others act when let go */
    if (h == GARDENER || h == SLEEPER) layers ^= bit;
    if (h == CONDUCTOR) chord = chord == w + 1 ? 0 : w + 1;
    if (h == GAMBLER) switch (w) {
        case 0: { int k = some(); if (k >= 0) reroll(k); break; }
        case 1: { int k = some(); if (k >= 0) { note[k].hz *= rnd() < 0.5f ? 0.5f : 2; note[k].hz = clamp(note[k].hz, 40, 1100); poke(k, 0.7f); } break; }
        case 2: luck_light = (rnd() - 0.5f) * 4; break;
        case 3: chr = rnd(); break;
        case 4: timer = 0; act = 0; for (int i = 0; i < FLIES; i++) detune[i] = rnd(); shake = 0.6f; break;
        case 5: layers = (uint8_t)(1 + (int)(rnd() * 63)); break;
    }
}
int shop_lights(void)
{
    switch (R.part[P_HANDS]) {
    case GARDENER: case SLEEPER: return layers;
    case STRIKER: { int l = 0; for (int i = 0, c = 0; i < NOTES; i++) if (note[i].on) { if (note[i].ping > 0.25f) l |= 1 << c; c++; } return l | (held & 48); }
    case CONDUCTOR: return chord ? 1 << (chord - 1) : 0;
    case SCULPTOR: return held;
    }
    return (int)(pokes * 2654435761u >> 26);                /* the gambler's lights just throw dice */
}

static void sleep_(void)                                    /* the sleeper plants for itself, and never keeps a chord for long */
{
    if ((dream -= MS) > 0) return;
    int c = sounding();
    dream = c < 3 ? 1.5f : dream_len * (0.5f + rnd());
    if (c < 3) { int k = 0; while (note[k].on) k++; note[k].on = 1; note[k].owner = -1 - k; note[k].age = ++order; note[k].oct = note[k].o = 0; reroll(k); }
    else reroll(some());
}

/* ================= all together ================= */
void shop_start(const recipe_t *r, float fade)
{
    static char *const z[] = {(char *)note, (char *)fly, (char *)calls, (char *)res, (char *)script, (char *)ga, (char *)gp, (char *)bed_a, (char *)layer, (char *)wire, (char *)pluck, (char *)pluck_n, (char *)wire_y, (char *)wire_g, (char *)sub_a, (char *)bits, (char *)past,
        (char *)es, (char *)eg, (char *)mgain, (char *)tg, (char *)tf, (char *)cg, (char *)bgain, (char *)mode, (char *)hit, (char *)cell, (char *)&W, (char *)&V};
    static const unsigned zs[] = {sizeof note, sizeof fly, sizeof calls, sizeof res, sizeof script, sizeof ga, sizeof gp, sizeof bed_a, sizeof layer, sizeof wire, sizeof pluck, sizeof pluck_n, sizeof wire_y, sizeof wire_g, sizeof sub_a, sizeof bits, sizeof past,
        sizeof es, sizeof eg, sizeof mgain, sizeof tg, sizeof tf, sizeof cg, sizeof bgain, sizeof mode, sizeof hit, sizeof cell, sizeof W, sizeof V};
    for (unsigned i = 0; i < sizeof zs / sizeof *zs; i++) for (volatile char *p = z[i], *e = z[i] + zs[i]; p < e;) *p++ = 0;
    R = *r;
    static const uint8_t many[P_SORTS] = {SHOP_BODIES, SHOP_BEHAVIORS, SHOP_HANDS, SHOP_FACES};
    for (int i = 0; i < P_SORTS; i++) if (R.part[i] >= many[i]) R.part[i] = 0;
    if (R.under > SHOP_BODIES || R.under == R.part[P_BODY] + 1) R.under = 0;       /* a body can't be under itself */
    for (int i = 0; i <= 512; i++) sine[i] = sin1((float)(i & 511) * (1 / 512.0f));
    rs = R.seed ^ 0x51DE9001u; if (!rs) rs = 1;
    rs2 = rs * 31;
    for (int i = 0; i < 8; i++) rnd();
    for (int i = 0; i < FLIES; i++) { detune[i] = rnd(); fly[i].p = (uint32_t)(rnd() * 4e9f); }
    scale = (int)(rnd() * 4); layers = 63; held = 0; chord = transpose = 0; order = 0;
    light = 0.55f; life = 0.5f; chr = 0.15f + 0.4f * rnd(); chr_now = chr; swell = 0.6f;
    bend = bend_to = hand_bend = cut = luck_light = fear = shake = 0; heat = 0.3f; hush = 1; cut_now = 4; level = 0;
    timer = 1; act = 0; step = steps = answering = 0; t = slow = 0; next_call = 0.3f; data_in = 2; data_n = 0; data_a = data_now = 0; spark = 0; sand_now = 0; hiss_a = 0;
    glide = 0.15f; dream = 0.5f; dream_len = 24; next_pluck = 0.4f; past_in = 0; alone = up_now = 0; next_grain = next_hit = 0.3f;
    for (int i = 0; i < 128; i++) past[i] = (uint8_t)(5 + 3 * sin1((float)i * 0.013f + detune[0]) + 2 * sin1((float)i * 0.037f));
    for (int i = 0; i < 260; i++) cell[(int)(rnd2() * 15.9f)][(int)(rnd2() * 63.9f)] = 1;
    up = 0; up_step = MS / fade; penx = peny = 0;
    for (int i = 0; i < DUST; i++) { mx[i] = rnd2() * 127; my[i] = rnd2() * 31; vx[i] = vy[i] = 0; }
}

static float dc;
static const float LOUD[SHOP_BODIES] = {1.5f, 1.55f, 1.8f, 1.15f, 2.1f, 1.7f, 1.5f, 1.05f, 1.75f, 1.5f, 2.2f, 0.42f,
    2.9f, 1.05f, 1.5f, 1.4f, 1.05f, 2.5f, 1.8f, 2.2f, 3.2f, 1.5f, 1.6f, 1.15f,
    0.90f, 2.31f, 2.09f, 1.85f, 0.63f, 1.98f, 1.13f, 1.78f, 4.01f, 0.76f, 0.67f, 0.58f, 3.16f, 2.05f, 1.12f};
static void sound_of(int body, float *b)
{
    switch (body) {
    case GLOW: glow(b); break;         case SWARM: swarm(b); break;     case CREATURES: creatures(b); break;
    case STATIC: static_(b); break;    case WIRES: wires(b); break;     case GRAINS: grains(b); break;
    case EROSION: erosion(b); break;   case MAGNET: magnet(b); break;   case THROAT: throat(b); break;
    case CHAOS: chaos(b); break;       case BYTES: bytes(b); break;     case SKIN: skin(b); break;
    case BOWL: bowl(b); break;         case MOTOR: motor(b); break;     case MODEM: modem(b); break;
    case FOLD: fold(b); break;         case STAIRS: stairs(b); break;   case SCAN: scan(b); break;
    case RULES: rules(b); break;       case PULSAR: pulsar(b); break;   case TEAR: tear(b); break;
    case ICE: ice(b); break;           case ONEBIT: onebit(b); break;   case WHISPER: whisper(b); break;
    case GUT: gut(b); break;           case RUST: rust(b); break;       case SWALLOW: swallow(b); break;
    case ORRERY: orrery(b); break;     case RAIN: rain(b); break;       case TEETH: teeth(b); break;
    case CHOIR1: choir(b); break;      case FEVER: fever(b); break;     case BONE: bone(b); break;
    case NERVE: nerve(b); break;       case FOSSIL: fossil(b); break;   case TONGUE: tongue(b); break;
    case MOTH: moth(b); break;         case TIDEWRACK: tidewrack(b); break;   default: halo(b);
    }
}
void shop_render(int16_t *out)
{
    float b[N];
    int freeze = R.part[P_HANDS] == SCULPTOR && (held & 1);
    for (int i = 0; i < N; i++) b[i] = 0;
    t += MS; if (t > 3600) t -= 3600;
    if (!freeze) switch (R.part[P_BEHAVIOR]) { case TIDES: tides(); break; case SLIPS: slips(); break; case COINS: coins(); break; case CALL: call(); break; case BREATH: breath(); break; case WANDER: wander(); break; case HEART: heart(); break; default: memory(); }
    if (R.part[P_HANDS] == SLEEPER) sleep_();
    fear = fear > 0 ? fear - MS / 9 : 0;
    shake *= 0.9985f;
    float extra = 0, want = fear > 0 ? (1 - fear) * (1 - fear) : 1;
    if (R.part[P_HANDS] == SCULPTOR) {
        if (held & 2) extra -= 1;
        if (held & 4) extra += 1;
        if (held & 16) want *= 0.04f;
        if (held & 32) shake = 1;
        extra += hand_bend;
    }
    if (R.part[P_HANDS] == STRIKER && (held & 32)) want = 0;
    if (R.part[P_HANDS] == CONDUCTOR) want *= 0.25f + 0.95f * swell;
    hush += (want - hush) * (want < hush ? 0.02f : 0.004f);
    bend += (bend_to + extra - bend) * 0.012f;
    chr_now += (chr - chr_now) * 0.006f;
    for (int i = 0; i < LAYERS; i++) layer[i] += ((float)(layers >> i & 1) - layer[i]) * 0.006f;
    for (int i = 0; i < NOTES; i++) {
        note_t *n = &note[i];
        n->a += ((n->on ? 1.0f : 0) - n->a) * (n->on ? 0.006f : 0.0025f);
        n->v += (n->vol - n->v) * (n->vol > n->v ? 0.03f : 0.006f);
        n->o += (n->oct - n->o) * glide;
        n->ping *= 0.9955f;
    }
    sound_of(R.part[P_BODY], b);
    if (R.under) {
        float u[N], keep = bend, rise = clamp((alone - 18) * (1 / 40.0f), 0, 1);
        for (int i = 0; i < N; i++) u[i] = 0;
        alone += MS; if (alone > 999) alone = 999;
        rise *= 0.55f + 0.45f * sin1(t * 0.027f);           /* it comes up in waves, not once and for all */
        float want_ = clamp(0.2f + 0.45f * heat * heat + 0.65f * rise + 0.3f * shake, 0, 0.95f);
        up_now += (want_ - up_now) * (want_ > up_now ? 0.0012f : 0.0006f);
        if (R.seed & 1) bend -= 1;                          /* half of them live an octave down */
        sound_of(R.under - 1, u);
        bend = keep;
        float gb = LOUD[R.part[P_BODY]] * (1.05f - 0.6f * up_now), gu = LOUD[R.under - 1] * up_now;
        for (int i = 0; i < N; i++) b[i] = b[i] * gb + u[i] * gu;
    } else for (int i = 0; i < N; i++) b[i] *= LOUD[R.part[P_BODY]];

    if (up < 1) up += up_step;
    float g = hush * (up < 1 ? up * up : 1), top = 0;
    for (int i = 0; i < N; i++) {
        dc += (b[i] - dc) * 0.002f;
        float y = clip((b[i] - dc) * g), a = y < 0 ? -y : y;
        if (a > top) top = a;
        out[i] = (int16_t)(y * 29000);
    }
    level += (top - level) * (top > level ? 0.05f : 0.004f);
    float c = 6.9f + (light - 0.55f) * 6 + cut + luck_light * 0.6f - fear * 1.5f;
    cut_now += (clamp(c, 1.6f, 9.5f) - cut_now) * 0.004f;
}
float shop_cut(void) { return cut_now; }
float shop_peak(void) { return 0.12f + 0.2f * heat + (R.part[P_BODY] == STATIC ? 0.08f : 0); }

/* ================= FACES ================= */
uint8_t shop_screen[512];
static void dot(int x, int y, int on)
{
    if (x < 0 || x > 127 || y < 0 || y > 31) return;
    uint8_t *p = &shop_screen[x + (y >> 3) * 128], m = (uint8_t)(1u << (y & 7));
    if (on) *p |= m; else *p &= (uint8_t)~m;
}
static void bar(int x, int y0, int y1) { for (; y0 <= y1; y0++) dot(x, y0, 1); }
static float open_, look, look_to, blink, seen_level, T;
static uint32_t seen_pokes;
static float timer_face;

static void eye(float d, int poked)
{
    open_ += (clamp(0.18f + seen_level * 1.3f, 0, 1) - open_) * clamp(d * 4, 0, 1);
    if (poked) { look_to = (rnd2() - 0.5f) * 44; if (rnd2() < 0.25f) blink = 1; }
    if (rnd2() < d * 0.12f) blink = 1;
    look += (look_to - look) * clamp(d * 5, 0, 1);
    blink = blink > 0 ? blink - d * 6 : 0;
    float o = open_ * (blink > 0 ? (blink > 0.5f ? blink * 2 - 1 : 1 - blink * 2) : 1), r = 11, pu = 3 + 4 * heat;
    for (int x = 0; x < 128; x++) {
        float u = ((float)x - 64) * (1 / 56.0f), h = 1 - u * u;
        if (h <= 0) continue;
        int top = 16 - (int)(h * o * 15), low = 16 + (int)(h * o * 13);
        dot(x, top, 1); dot(x, low, 1);
        if ((x & 7) == 4) dot(x, top - 2, 1);
        float dx = (float)x - 64 - look;
        for (int y = top + 1; y < low; y++) {
            float dy = (float)y - 16, q = dx * dx + dy * dy;
            if (q > r * r) continue;
            int shine = dx > 1 && dx < 5 && dy < -1 && dy > -5;
            dot(x, y, !shine && (q < pu * pu || q > (r - 1.5f) * (r - 1.5f) || ((x * 5 + y * 3) % 7 == 0)));
        }
    }
}
static void sea(int poked)
{
    if (poked) blink = 1;
    blink *= 0.94f;
    float ph = sin1(T * 0.01f + detune[0]);
    for (int y = -7; y <= 7; y++) for (int x = -7; x <= 7; x++) {       /* a moon, which has its own month */
        float e = (float)(x - (int)(ph * 9));
        if (x * x + y * y < 50 && e * e + (float)(y * y) > 40) dot(100 + x, 9 + y, 1);
    }
    for (int k = 0; k < 4; k++) if (note[k].a > 0.05f) {                /* a stone for every note */
        int x = 10 + (note[k].num * 11) % 74, h = 3 + (int)(9 * note[k].v * note[k].a);
        for (int i = -3; i <= 3; i++) bar(x + i, 20 - h + (i * i) / 3, 20);
    }
    for (int j = 0; j < 4; j++) for (int x = 0; x < 128; x++) {
        float a = 0.6f + seen_level * (1.5f + (float)j) + blink * 1.5f, f = (float)x;
        int y = 19 + j * 4 + (int)(a * sin1(f * (0.021f - 0.003f * (float)j) + T * (0.10f + 0.05f * (float)j)) + 0.6f * a * sin1(f * 0.047f - T * 0.13f));
        if (j == 0) for (int q = y + 1; q < 32; q++) dot(x, q, 0);
        if (j == 0 || ((x + j * 13) % (6 + j * 3)) > 1) dot(x, y, 1);
    }
}
static void specks(float d, int poked)
{
    float cx = 64 + 34 * sin1(T * 0.031f), cy = 16 + 7 * sin1(T * 0.053f), pull = 9 * (1.1f - chr_now), kick = poked ? 46 : 0;
    d = clamp(d, 0, 0.05f);
    for (int i = 0; i < DUST; i++) {
        vx[i] += ((cx - mx[i]) * pull * 0.3f + (rnd2() - 0.5f) * (120 + 900 * seen_level)) * d + (rnd2() - 0.5f) * kick * 2;
        vy[i] += ((cy - my[i]) * pull * 0.5f + (rnd2() - 0.5f) * (80 + 500 * seen_level)) * d + (rnd2() - 0.5f) * kick;
        vx[i] *= 1 - d * 1.2f; vy[i] *= 1 - d * 1.6f;
        mx[i] += vx[i] * d; my[i] += vy[i] * d;
        if (mx[i] < 0 || mx[i] > 127) vx[i] = -vx[i];
        if (my[i] < 0 || my[i] > 31) vy[i] = -vy[i];
        mx[i] = clamp(mx[i], 0, 127); my[i] = clamp(my[i], 0, 31);
        int x = (int)mx[i], y = (int)my[i];
        dot(x, y, 1);
        if (i % 5 == 0) { dot(x + 1, y, 1); dot(x, y + 1, 1); dot(x + 1, y + 1, 1); }
    }
}
static void ink(int x, int y) { if (x >= 0 && x < 128 && y >= 0 && y < 32) script[x + (y >> 3) * 128] |= (uint8_t)(1u << (y & 7)); }
static void write_(float d, int poked)                      /* a letter in no alphabet, whenever something happens */
{
    timer_face -= d;
    if (poked || (timer_face < 0 && seen_level > 0.03f)) {
        timer_face = 1.6f;
        if (penx > 116) { penx = 0; peny++; }
        if (peny > 2) {                                     /* a full page moves up a line and forgets its first */
            peny = 2;
            for (int x = 0; x < 128; x++) {
                uint32_t c = (uint32_t)script[x] | (uint32_t)script[x + 128] << 8 | (uint32_t)script[x + 256] << 16 | (uint32_t)script[x + 384] << 24;
                c >>= 10;
                for (int p = 0; p < 4; p++) script[x + p * 128] = (uint8_t)(c >> (8 * p));
            }
        }
        float x = (float)penx + 2, y = (float)(peny * 10) + 2 + rnd2() * 5, a = rnd2(), turn = (rnd2() - 0.5f) * 0.16f;
        int n = 9 + (int)(rnd2() * 14 + heat * 8), x0 = penx, y0 = peny * 10 + 1;
        for (int i = 0; i < n; i++) {
            ink((int)x, (int)y);
            x += sin1(a + 0.25f); y += sin1(a); a += turn;
            if (rnd2() < 0.18f) turn = (rnd2() - 0.5f) * 0.3f;
            if (x < (float)x0) x = (float)x0;
            if (x > (float)x0 + 8) x = (float)x0 + 8;
            if (y < (float)y0) y = (float)y0;
            if (y > (float)y0 + 7) y = (float)y0 + 7;
        }
        if (rnd2() < 0.3f) { ink(x0 + 4, y0 - 1); ink(x0 + 5, y0 - 1); }
        penx += rnd2() < 0.2f ? 16 : 10;
    }
    for (int i = 0; i < 512; i++) shop_screen[i] = script[i];
    if ((int)(T * 2) & 1) bar(penx + 1, peny * 10 + 2, peny * 10 + 8);
}
static void orbits(void)                                    /* each note a small moon: high ones hurry */
{
    for (int y = -4; y <= 4; y++) for (int x = -4; x <= 4; x++) if (x * x + y * y < 6 + (int)(12 * seen_level)) dot(64 + x, 16 + y, 1);
    for (int k = 0; k < NOTES; k++) {
        float rx = 17 + 13 * (float)k, ry = 5.5f + 3.1f * (float)k;
        for (int i = 0; i < 40 + k * 14; i += 2) { float a = (float)i / (40 + 14 * (float)k); dot(64 + (int)(rx * sin1(a)), 16 + (int)(ry * sin1(a + 0.25f)), 1); }
        if (note[k].a < 0.05f) continue;
        orbit[k] += (0.03f + note[k].hz * 0.0007f) * 0.036f * (1 + 6 * note[k].ping);
        if (orbit[k] > 1) orbit[k] -= 1;
        int x = 64 + (int)(rx * sin1(orbit[k])), y = 16 + (int)(ry * sin1(orbit[k] + 0.25f)), r = 1 + (int)(2.4f * note[k].v * note[k].a + note[k].ping);
        for (int j = -r - 1; j <= r + 1; j++) for (int i = -r - 1; i <= r + 1; i++) { int q = i * i + j * j; if (q <= (r + 1) * (r + 1)) dot(x + i, y + j, q <= r * r); }
    }
}
static void strata(float d)                                 /* the sound settles like mud, and the past drifts left */
{
    past_in += d;
    while (past_in > 0.11f) { past_in -= 0.11f; for (int i = 0; i < 127; i++) past[i] = past[i + 1]; past[127] = (uint8_t)(clamp(seen_level * 1.25f, 0, 1) * 27); }
    for (int x = 0; x < 128; x++) {
        int h = past[x], top = 30 - h;
        dot(x, top, 1);
        for (int y = top + 2; y < 32; y++) {
            int deep = y - top;
            dot(x, y, deep < 6 ? ((x + y) & 1) : deep < 13 ? !(y & 3) : ((x * 7 + y * 5) % 11) < 2);
        }
    }
}
static void cells(float d, int poked)                       /* small lives. Each new sound drops a few more in the dish */
{
    for (int k = 0; k < 2 && poked; k++) { int x = 4 + (int)(rnd2() * 55), y = 2 + (int)(rnd2() * 11); for (int j = 0; j < 4; j++) for (int i = 0; i < 5; i++) if (rnd2() < 0.55f) cell[(y + j) & 15][(x + i) & 63] = 1; }
    past_in += d;
    if (past_in > 0.13f) {
        past_in = 0;
        for (int y = 0; y < 16; y++) for (int x = 0; x < 64; x++) {
            int c = 0;
            for (int j = -1; j < 2; j++) for (int i = -1; i < 2; i++) if (i || j) c += cell[(y + j) & 15][(x + i) & 63] & 1;
            if (c == 3 || (c == 2 && (cell[y][x] & 1))) cell[y][x] |= 2;
        }
        for (int y = 0; y < 16; y++) for (int x = 0; x < 64; x++) cell[y][x] >>= 1;
    }
    for (int y = 0; y < 16; y++) for (int x = 0; x < 64; x++) if (cell[y][x] & 1) { dot(x * 2, y * 2, 1); dot(x * 2 + 1, y * 2, 1); dot(x * 2, y * 2 + 1, 1); if (seen_level > 0.25f) dot(x * 2 + 1, y * 2 + 1, 1); }
}
static void cracks(int poked)                               /* it splits when something happens, and heals while you wait */
{
    if (poked) {
        float x = rnd2() * 128, y = rnd2() < 0.5f ? 31 : 0, a = y > 1 ? 0.5f : 0;
        int n = 12 + (int)(rnd2() * 26 + 24 * heat);
        for (int i = 0; i < n; i++) {
            float go_ = a + (rnd2() - 0.5f) * 0.42f;
            for (int j = 0; j < 3; j++) { x += sin1(go_); y += sin1(go_ + 0.25f); ink((int)x, (int)y); if (i < 4) ink((int)x + 1, (int)y); }
            if (rnd2() < 0.12f) { float bx = x, by_ = y, ba = go_ + (rnd2() < 0.5f ? 0.14f : -0.14f); for (int j = 0; j < 9; j++) { bx += sin1(ba); by_ += sin1(ba + 0.25f); ink((int)bx, (int)by_); } }
        }
    }
    for (int i = 0; i < 9; i++) script[(int)(rnd2() * 511.9f)] &= (uint8_t)~(1u << (int)(rnd2() * 7.9f));
    for (int i = 0; i < 512; i++) shop_screen[i] = script[i];
    int h = (int)(seen_level * 13);                         /* and light gets out from underneath */
    for (int i = 0; i < h * 6; i++) { int x = (int)(rnd2() * 127.9f), y = 31 - (int)(rnd2() * rnd2() * (float)h); dot(x, y, 1); }
}
void shop_draw(float d)
{
    int poked = pokes != seen_pokes;
    seen_pokes = pokes; seen_level = level; T += d;
    if (T > 3600) T -= 3600;
    for (int i = 0; i < 512; i++) shop_screen[i] = 0;
    switch (R.part[P_FACE]) { case EYE: eye(d, poked); break; case SEA: sea(poked); break; case SPECKS: specks(d, poked); break; case SCRIPT: write_(d, poked); break; case ORBITS: orbits(); break; case STRATA: strata(d); break; case CELLS: cells(d, poked); break; default: cracks(poked); }
}

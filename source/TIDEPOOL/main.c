/* TIDEPOOL: worlds inside worlds, for the JT-4000 Micro. Built with github.com/HelgeSverre/jt4000-sdk
 *
 * Plant notes with the touch keys, then turn SELECT to sink into them: the same notes heard closer
 * and closer, from a still surface to a swarm of specks. Under the dark is another pool's surface.
 *
 *   touch keys    plant a note / lift it again (up to four)
 *   SELECT turn   right sinks, left rises
 *   SELECT press  startle: everyone goes silent, then creeps back
 *   CUTOFF        light: the analog filter, on top of each depth's own murk
 *   RESONANCE     life: how much is going on
 *   six buttons   put a kind of creature to sleep, or wake it. Its light flickers when it calls:
 *                 OSC limpets, LFO anemones, FILTER bubbles, AMP shrimp, ARP whelks, SETTINGS toadfish
 *   USB MIDI      notes plant while held; CC74 light, CC71 life
 *   OSC+SETTINGS  held together: update mode
 *
 * All sound state belongs to the audio interrupt; the main loop changes it between jt_irq_off/on. */
#include "jt4000.h"
#include "jt_dsp.h"

#define RATE 32000.0f
#define VOICES 20
#define NOTES 4
#define RES 12
#define STEP 16                                 /* samples between envelope and pitch updates */
#define PH 4294967296.0f
#define DETENT 24                               /* encoder counts for one depth: about 8 depths a turn */

enum { SURFACE, SHALLOWS, WEEDS, CREATURES, SWARM, DARK, DEPTHS };
enum { LIMPET, ANEMONE, BUBBLE, SHRIMP, WHELK, TOADFISH, KINDS, BIG = KINDS };

static const float BIRTHS[DEPTHS] = {0.9f, 2.4f, 4.5f, 3.2f, 0.0f, 0.45f};      /* a second, at half life */
static const float LENGTH[DEPTHS] = {5.0f, 1.9f, 0.42f, 0.7f, 0.05f, 7.0f};     /* seconds */
static const float BED[DEPTHS]    = {0.9f, 0.65f, 0.38f, 0.22f, 0.2f, 0.6f};    /* the plain note underneath */
static const float WASH[DEPTHS]   = {0.10f, 0.07f, 0.035f, 0.02f, 0.012f, 0.05f};
static const float OPEN[DEPTHS]   = {6.95f, 7.2f, 6.95f, 7.3f, 7.75f, 4.65f};   /* octaves above 30 Hz */
static const float PEAK[DEPTHS]   = {0.10f, 0.14f, 0.26f, 0.22f, 0.18f, 0.38f};
static const float LOUD[DEPTHS]   = {0.75f, 0.75f, 1.2f, 1.7f, 1.8f, 1.0f};
static const int8_t OCT[DEPTHS]   = {0, 0, 1, 1, 2, -1};
static const float CROWD[DEPTHS][KINDS] = {
    {3, 3, 0.2f, 0, 0, 0}, {5, 2, 2, 0.1f, 0, 0}, {1, 0.4f, 7, 0.8f, 0.5f, 0},
    {0.5f, 0.3f, 0.8f, 0.7f, 5, 1.3f}, {2, 0, 4, 2, 2, 0}, {0.6f, 2, 0.1f, 0.1f, 0, 4}};
static const float TUNING[5][5] = {             /* each pool down has its own, all pure ratios */
    {1, 9 / 8.f, 5 / 4.f, 3 / 2.f, 5 / 3.f}, {1, 7 / 6.f, 4 / 3.f, 3 / 2.f, 7 / 4.f},
    {1, 9 / 8.f, 4 / 3.f, 3 / 2.f, 16 / 9.f}, {1, 6 / 5.f, 3 / 2.f, 8 / 5.f, 9 / 5.f},
    {1, 5 / 4.f, 11 / 8.f, 3 / 2.f, 7 / 4.f}};

typedef struct { float ratio, pulse, len, bend, x, y, shy; uint8_t kind; } creature_t;
typedef struct {
    float age, d_age, attack, inv_a, inv_r;     /* envelope: age runs 0..1 */
    float hz, glide, fm, fm_ratio, am, am_ph, level, keep, d_keep, env, e_now, x, y;
    uint32_t ph, mph;
    uint8_t on, kind;
} voice_t;
typedef struct { float hz, a; uint32_t p, q; int8_t note; bool on; } bed_t;

/* ---- the pool: owned by the audio interrupt ---- */
static voice_t voice[VOICES];
static bed_t bed[NOTES];
static creature_t here[RES], big_one;
static float sine[513];
static int depth, z;                            /* depth: every level ever, up and down. z: 0..5 */
static uint8_t awake = 0x3F;
static float light = 0.55f, life = 0.5f, fear, splash, wave;
static float now, next_birth = 0.2f, wave_in = 40.0f, big_in = 40.0f, big_at = -1.0f, clk;
static float answer_in = -1.0f, answer_hz;
static int answer_who;
static uint32_t seed = 0x51DE9001;
static volatile uint32_t blocks;                /* 2 ms each */

static float rnd(void) {                        /* 0..1 */
    seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
    return (float)(seed >> 8) * (1.0f / 16777216.0f);
}
static float hash(uint32_t a, uint32_t b) {
    uint32_t h = a * 374761393u + b * 668265263u + 1234567u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) >> 8) * (1.0f / 16777216.0f);
}
static float ln(float u) {                      /* good to a few percent, enough for waiting times */
    union { float f; uint32_t i; } v = {u};
    return ((float)v.i * (1.0f / 8388608.0f) - 126.94f) * 0.6931f;
}
static float clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

/* The same twelve are always waiting at the same depth: go away, come back, and they're there. */
static void settle(void) {
    z = depth % DEPTHS;
    if (z < 0) z += DEPTHS;
    int m = ((depth - z) / DEPTHS) % 5;
    if (m < 0) m += 5;
    float total = 0;
    for (int k = 0; k < KINDS; k++) total += CROWD[z][k];
    for (int i = 0; i < RES; i++) {
        uint32_t s = (uint32_t)depth * 31u, n = (uint32_t)i + 1u;
        creature_t *c = &here[i];
        float pick = hash(s + 1, n) * total;
        int k = 0;
        while (k < KINDS - 1 && (pick -= CROWD[z][k]) > 0) k++;
        c->kind = (uint8_t)k;
        c->ratio = TUNING[m][(int)(hash(s + 2, n) * 5.0f)] * jt_exp2((float)(OCT[z] + (int)(hash(s + 3, n) * 2.0f)));
        c->pulse = 6.0f + hash(s + 4, n) * 15.0f;
        c->len = 0.6f + hash(s + 5, n) * 0.9f;
        c->bend = hash(s + 6, n);
        c->x = 0.04f + hash(s + 7, n) * 0.88f;
        c->y = 0.15f + hash(s + 8, n) * 0.7f;
        c->shy = hash(s + 9, n);
    }
}

static void spawn(const creature_t *c, float root, float dur) {
    if (c->kind < KINDS && !(awake >> c->kind & 1)) return;
    voice_t *v = 0;
    for (int i = 0; i < VOICES; i++) if (!voice[i].on) { v = &voice[i]; break; }
    if (!v) return;
    float hz = root * c->ratio, d = dur * c->len, slide = 0, fm = 0, fr = 1, at = 0.3f, am = 0, l = 0.17f;
    switch (c->kind) {
    case LIMPET:  at = d > 3.0f ? 0.11f : 0.01f; fm = 0.9f; fr = 2; l = 0.2f; break;         /* a glassy tone */
    case ANEMONE: at = 0.45f; am = -(0.5f + c->bend * 2.0f); l = 0.16f; break;               /* opens and closes */
    case BUBBLE:  if (d > 0.5f) d = 0.5f;                                                    /* always rising */
                  slide = 0.6f + c->bend * 1.6f; at = 0.12f; break;
    case SHRIMP:  hz = 1700.0f + c->bend * 2600.0f; d = 0.012f + c->bend * 0.03f;            /* a snap */
                  fm = 4; fr = 1.73f; at = 0.02f; l = 0.16f; break;
    case WHELK:   hz *= 1.5f; am = c->pulse; at = 0.1f; slide = (c->bend - 0.5f) * 0.5f; break;   /* chatters */
    case TOADFISH: hz *= 0.5f; slide = -0.35f; fm = 1.6f + c->bend * 2.0f; fr = 0.5f; at = 0.25f; /* growls */
                  am = dur > 3.0f ? -0.7f : c->pulse * 1.6f; l = 0.21f; break;
    default:      slide = c->bend; fm = 0.8f; fr = 0.5f; at = 0.5f; am = -0.35f; l = 0.3f;    /* the big one */
    }
    while (hz > 6000.0f) hz *= 0.5f;
    float n = d * RATE;
    v->age = 0; v->d_age = 1.0f / n; v->attack = at; v->inv_a = 1.0f / at; v->inv_r = 1.0f / (1.0f - at);
    v->hz = hz * (1.0f + (rnd() - 0.5f) * 0.006f);
    v->glide = jt_exp2(slide * (float)STEP / n);
    v->fm = fm; v->fm_ratio = fr; v->am = am; v->am_ph = 0;
    v->level = l * (0.6f + 0.4f * rnd());
    v->keep = 1; v->d_keep = 1; v->env = v->e_now = 0;
    v->x = c->x; v->y = c->y; v->ph = v->mph = 0; v->kind = c->kind;
    v->on = 1;
}

/* ---- what the main loop asks for (with the interrupt off) ---- */
static void go(int to) {
    float bend = to > depth ? -1.3f : 1.3f;     /* looking closer slows everything down */
    depth = to;
    settle();
    next_birth = 0.15f; answer_in = -1; big_at = -1; big_in = 25.0f + rnd() * 50.0f;
    for (int i = 0; i < VOICES; i++)
        if (voice[i].on && voice[i].d_keep == 1.0f) {
            voice[i].d_keep = 1.0f - 4.0f * (float)STEP / RATE;
            voice[i].glide = jt_exp2(bend * (float)STEP / RATE);
        }
}
static void startle(void) {
    fear = 1; splash = 1; answer_in = -1; big_at = -1;
    for (int i = 0; i < VOICES; i++) voice[i].d_keep = 1.0f - 14.0f * (float)STEP / RATE;
}
static bool planted(int note) {
    for (int i = 0; i < NOTES; i++) if (bed[i].on && bed[i].note == note) return true;
    return false;
}
static void lift(int note) { for (int i = 0; i < NOTES; i++) if (bed[i].note == note) bed[i].on = false; }
static void plant(int note) {
    static uint32_t order, stamp[NOTES];
    if (planted(note)) return;
    int at = -1, on = 0, oldest = 0;
    for (int i = 0; i < NOTES; i++) {
        if (bed[i].on) { on++; if (!bed[oldest].on || stamp[i] < stamp[oldest]) oldest = i; }
        else if (at < 0 || bed[i].a < bed[at].a) at = i;
    }
    if (on == NOTES) at = oldest;               /* a fifth note washes the first one away */
    bed[at].note = (int8_t)note;
    bed[at].hz = jt_note_hz((float)note);
    bed[at].a *= 0.3f;
    bed[at].on = true;
    stamp[at] = ++order;
    if (splash < 0.25f) splash = 0.25f;
    for (int i = 0; i < 3; i++) {
        creature_t c = {(float)(2 + i), 9, 1, 0.5f, 0.2f + 0.6f * rnd(), 0.4f, 0, BUBBLE};
        spawn(&c, bed[at].hz, 0.35f);
    }
}

/* ---- once a millisecond: who calls, and what the water does ---- */
static float bed_now, wash_now, cut_now = 4.0f, peak_now, loud_now = 1.0f;
static float root(void) {
    int n = 0;
    for (int i = 0; i < NOTES; i++) n += bed[i].on;
    if (!n) return 0;
    int pick = (int)(rnd() * (float)n);
    for (int i = 0; i < NOTES; i++) if (bed[i].on && pick-- == 0) return bed[i].hz;
    return 0;
}
static int someone(void) { int i = (int)(rnd() * (float)RES); return here[i].shy < 1.0f - fear ? i : -1; }

static void tick(void) {
    static float t47, t31;
    const float dt = 0.001f;
    now += dt;
    t47 += dt / 47.0f; if (t47 >= 1) t47 -= 1;
    t31 += dt / 31.0f; if (t31 >= 1) t31 -= 1;
    float tide = 0.6f * jt_sin(t47) + 0.4f * jt_sin(t31);
    if (fear > 0) fear -= dt / 14.0f; else fear = 0;
    splash *= 0.99714f;
    if ((wave_in -= dt) < 0) wave_in = 45.0f + rnd() * 60.0f;
    wave = 0;
    if (wave_in < 5.0f) { wave = jt_sin((5.0f - wave_in) * 0.1f); wave *= wave; }        /* a wave comes over */

    bed_now  += (BED[z] * (1.0f - 0.8f * fear) * (1.0f + 0.15f * tide) - bed_now) * 0.0014f;
    wash_now += (WASH[z] * (1.0f + 0.6f * tide) + 0.16f * wave - wash_now) * 0.0025f;
    cut_now  += (OPEN[z] + (light - 0.55f) * 5.5f + tide * 0.45f + wave * 0.8f - fear * 1.2f - cut_now) * 0.0029f;
    peak_now += (PEAK[z] - peak_now) * 0.0017f;
    loud_now += (LOUD[z] - loud_now) * 0.002f;
    for (int i = 0; i < NOTES; i++) bed[i].a += ((bed[i].on ? 1.0f : 0.0f) - bed[i].a) * (bed[i].on ? 0.00083f : 0.00056f);

    float r = root();
    if (r == 0) { big_at = -1; return; }
    if (answer_in >= 0 && (answer_in -= dt) < 0) { answer_in = -1; spawn(&here[answer_who], answer_hz, LENGTH[z] * 0.8f); }
    float vigour = (0.15f + life * life * 3.4f) * (1.0f - fear) * (1.0f - 0.7f * wave) * (1.0f + 0.3f * tide);

    if (z == SWARM) {                           /* the swarm ticks in step with a note, so together they hum it */
        float f = 0;
        for (int i = 0; i < NOTES && f == 0; i++) if (bed[i].on) f = bed[i].hz;
        while (f > 62.0f) f *= 0.5f;
        clk += f * dt;
        if (clk >= 1) {
            clk -= 1;
            int w = rnd() < vigour * 0.75f ? someone() : -1;
            if (w >= 0) spawn(&here[w], r, LENGTH[z] * (0.6f + rnd()));
        }
    } else if ((next_birth -= dt) < 0) {
        next_birth = clamp(-ln(rnd() + 1e-6f) / (BIRTHS[z] * vigour + 0.02f), 0.004f, 9.0f);
        int w = someone();
        if (w >= 0) {
            spawn(&here[w], r, LENGTH[z]);
            if (z == CREATURES && answer_in < 0 && rnd() < 0.5f) {              /* and somebody answers */
                int o = someone();
                if (o >= 0) { answer_who = o; answer_hz = r; answer_in = 0.25f + rnd() * 0.5f; }
            }
        }
    }
    if (z == DARK) {                            /* once in a while, something very large goes by */
        if (big_at >= 0) { if ((big_at += dt / 14.0f) >= 1) big_at = -1; }
        else if ((big_in -= dt) < 0) {
            big_in = 60.0f + rnd() * 80.0f; big_at = 0;
            big_one.kind = BIG; big_one.len = 1; big_one.x = 0.5f; big_one.y = 0.5f;
            big_one.ratio = 0.75f; big_one.bend = -0.585f; spawn(&big_one, r, 12.0f);
            big_one.ratio = 1.0f; big_one.bend = 0.585f; spawn(&big_one, r, 13.5f);
        }
    }
}

static inline float wavetable(uint32_t ph) {
    uint32_t at = ph >> 23;
    return sine[at] + (sine[at + 1] - sine[at]) * ((float)((ph >> 7) & 0xFFFF) * (1.0f / 65536.0f));
}

static void render(int16_t *out, int n) {
    static float n1, n2, started;
    blocks++;
    for (int at = 0; at < n; at += STEP) {
        float buf[STEP];
        if (!(at & 31)) tick();
        float w = wash_now + splash * 0.5f;
        for (int i = 0; i < STEP; i++) {
            float s = rnd() * 2.0f - 1.0f;
            n1 += (s - n1) * 0.18f; n2 += (n1 - n2) * 0.02f;
            buf[i] = (n1 - n2) * w;
        }
        for (int b = 0; b < NOTES; b++) {
            bed_t *o = &bed[b];
            float a = o->a * bed_now * 0.085f;
            if (a < 1e-5f) continue;
            uint32_t p = o->p, q = o->q, dp = (uint32_t)(o->hz * (PH / RATE)), dq = (uint32_t)(o->hz * (1.0021f * PH / RATE));
            for (int i = 0; i < STEP; i++) {
                p += dp; q += dq;
                float A = wavetable(p), B = wavetable(q);
                buf[i] += a * (A + B + 0.45f * A * B + 0.22f * wavetable(p * 3u));
            }
            o->p = p; o->q = q;
        }
        for (int k = 0; k < VOICES; k++) {
            voice_t *v = &voice[k];
            if (!v->on) continue;
            v->age += v->d_age * (float)STEP;
            v->keep *= v->d_keep;
            float e = 0;
            if (v->age < 1 && v->keep > 0.004f) {
                if (v->age < v->attack) { e = v->age * v->inv_a; e = e * e * (3.0f - 2.0f * e); }
                else { e = (1.0f - v->age) * v->inv_r; e *= e; }
            } else v->on = 0;                   /* this last piece fades to nothing */
            if (v->am != 0) {
                float r = v->am < 0 ? -v->am : v->am;
                v->am_ph += r * ((float)STEP / RATE);
                if (v->am_ph >= 1) v->am_ph -= 1;
                float m = 0.5f - 0.5f * jt_sin(v->am_ph < 0.75f ? v->am_ph + 0.25f : v->am_ph - 0.75f);
                e *= v->am > 0 ? m * m : 0.5f + 0.5f * m;
            }
            e *= v->keep;
            v->hz *= v->glide;
            v->env = e;
            float a = v->e_now, da = (e * v->level - a) * (1.0f / STEP);
            v->e_now = e * v->level;
            uint32_t p = v->ph, dp = (uint32_t)(clamp(v->hz, 8.0f, 9000.0f) * (PH / RATE));
            if (v->fm > 0) {
                uint32_t m = v->mph, dm = (uint32_t)(clamp(v->hz * v->fm_ratio, 4.0f, 9000.0f) * (PH / RATE));
                float idx = v->fm * e * (16777216.0f / 6.2831853f);
                for (int i = 0; i < STEP; i++) {
                    p += dp; m += dm; a += da;
                    buf[i] += a * wavetable(p + ((uint32_t)(int32_t)(idx * wavetable(m)) << 8));
                }
                v->mph = m;
            } else
                for (int i = 0; i < STEP; i++) { p += dp; a += da; buf[i] += a * wavetable(p); }
            v->ph = p;
        }
        if (started < 1) started += (float)STEP / (RATE * 4.0f);                /* four seconds to come up */
        float g = loud_now * 1.25f * started * started;
        for (int i = 0; i < STEP; i++) out[at + i] = (int16_t)(jt_softclip(buf[i] * g) * 30000.0f);
    }
    jt_filter((uint16_t)(clamp(cut_now, 1.6f, 9.5f) * (1.0f / 0.0095f)), (uint16_t)(peak_now * 1000.0f));
}

/* ---- the screen ---- */
typedef struct { uint8_t kind; float x, y, e; } seen_t;
static const uint8_t PIC[KINDS][5] = {          /* rows, leftmost pixel = bit 7 */
    {0x40, 0xE0, 0xE0}, {0xA8, 0x70, 0x20}, {0x40, 0xA0, 0x40}, {0x90, 0x60}, {0x60, 0xD0, 0xB0, 0x60}, {0xCC, 0x76, 0xFE, 0x7C}};
static const uint8_t PW[KINDS] = {3, 5, 3, 4, 4, 7}, PT[KINDS] = {3, 3, 3, 2, 4, 4};
static const uint8_t MOTES[DEPTHS] = {26, 16, 20, 10, 46, 7};
static float mx[46], my[46], zoom;
static uint32_t dust = 77;
static float speck(void) { dust = dust * 1664525u + 1013904223u; return (float)(dust >> 8) * (1.0f / 16777216.0f); }

static void box(int x, int y, int w, int h, bool on) {
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++)
            if (i >= 0 && i < 128 && j >= 0 && j < 32) jt_oled_pixel(i, j, on);
}
static float wobble(float cycles) { cycles -= (float)(int)cycles; return jt_sin(cycles < 0 ? cycles + 1 : cycles); }

static void draw(const seen_t *s, int count, int level, float t, float big, uint32_t stalks) {
    jt_oled_clear();
    zoom *= 0.84f;
    float grow = 1.0f + zoom * 0.22f;
    for (int i = 0; i < 46; i++) {              /* drifting specks: sinking makes them rush past */
        mx[i] = 64 + (mx[i] - 64) * grow + 0.12f * wobble(t * 0.16f + (float)i * 0.159f);
        my[i] = 16 + (my[i] - 16) * grow - 0.04f;
        if (mx[i] < 0 || mx[i] >= 124 || my[i] < 0 || my[i] >= 32) {
            mx[i] = zoom > 0.1f ? 64 + (speck() - 0.5f) * 37 : speck() * 124;
            my[i] = zoom > 0.1f ? 11 + speck() * 10 : zoom < -0.1f ? speck() * 32 : 31;
        }
        if (i < MOTES[level]) box((int)mx[i], (int)my[i], 1, 1, true);
    }
    if (level <= SHALLOWS)
        for (int x = 0; x < 124; x++)
            box(x, (int)((level ? 4.0f : 12.0f) + 2.2f * wobble((float)x * 0.0143f + t * 0.127f) + 1.3f * wobble((float)x * 0.0334f - t * 0.175f + 100.0f)), 1, 1, true);
    if (level == WEEDS)
        for (int a = 0; a < 6; a++)
            for (int y = 8 + a * 5 % 13; y < 32; y++) box(8 + a * 21 + (int)(3.0f + 2.5f * wobble((float)y * 0.0477f + t * 0.159f + (float)a * 0.159f)), y, 1, 1, true);
    if (level == DARK)
        for (int x = 0; x < 124; x++) box(x, 29 + (int)(1.0f + 1.4f * wobble((float)x * 0.008f)), 1, 1, true);
    if (big >= 0) {                             /* a long back, a tail, one open eye */
        float cx = -60.0f + big * 250.0f;
        for (int x = 0; x < 124; x++) {
            float u = ((float)x - cx) * (1.0f / 58.0f);
            if (u < -1 || u > 1) continue;
            float body = (1 - u * u) * (u > 0 ? 11.0f : 11.0f + 5.0f * u) + (u < -0.8f ? (-0.8f - u) * 34.0f : 0);
            int top = 15 - (int)body, end = 15 + (int)(body * 0.8f);
            box(x, top, 1, end - top + 1, false);
            box(x, top, 1, 1, true); box(x, end, 1, 1, true);
            if (((x * 7 + top * 3) & 15) == 0) box(x, top + 3, 1, 1, true);
        }
        box((int)cx + 37, 10, 5, 4, true); box((int)cx + 39, 11, 2, 2, false);
    }
    for (int i = 0; i < count; i++) {
        if (s[i].kind >= KINDS) continue;
        int k = s[i].kind, m = (level == CREATURES || level == DARK) && s[i].e > 0.15f ? 2 : 1;
        int x = (int)(s[i].x * 118.0f) - PW[k] * m / 2, y = (int)(s[i].y * 32.0f) - PT[k] * m / 2;
        if (level == SWARM) { m = s[i].e > 0.4f ? 2 : 1; box(x, y, m, m, true); continue; }
        box(x - 1, y - 1, PW[k] * m + 2, PT[k] * m + 2, false);
        for (int r = 0; r < PT[k]; r++)
            for (int c = 0; c < PW[k]; c++) if (PIC[k][r] >> (7 - c) & 1) box(x + c * m, y + r * m, m, m, true);
    }
    for (int k = 0; k < 16; k++) if (stalks >> k & 1) { box(3 + k * 15 / 2, 28, 1, 4, true); box(2 + k * 15 / 2, 27, 3, 1, true); }
    for (int i = 0; i < DEPTHS; i++) box(i == level ? 125 : 127, 3 + i * 5, i == level ? 3 : 1, i == level ? 2 : 1, true);
}

/* bits 0..5: OSC LFO FILTER AMP ARP SETTINGS, bit 6: SELECT. Debounced. */
static uint8_t buttons(void) {
    static uint8_t state, count[7];
    uint8_t k = jt_keys_raw(0), raw = 0;
    if (jt_button_osc()) raw |= 1;
    if (k & JT_KEY_LFO) raw |= 2;
    if (k & JT_KEY_FILTER) raw |= 4;
    if (k & JT_KEY_AMP) raw |= 8;
    if (k & JT_KEY_ARP) raw |= 16;
    if (jt_button_settings()) raw |= 32;
    if (k & JT_KEY_SELECT) raw |= 64;
    for (int i = 0; i < 7; i++) {
        bool on = raw >> i & 1, was = state >> i & 1;
        if (on == was) count[i] = 0;
        else if (++count[i] >= (on ? 2 : 4)) { state ^= (uint8_t)(1u << i); count[i] = 0; }
    }
    return state;
}

int main(void) {
    static seen_t seen[VOICES];
    static float knob[2], cc[2] = {-1, -1}, cc_pot[2];
    uint8_t held = 0, lights = 0xFF, ev[4];
    uint16_t last_bits = 0, stable = 0, touched = 0;
    int quiet = 0, frame = 0, still = 0;
    bool both = false, stirred = false;

    jt_init();
    for (int i = 0; i <= 512; i++) sine[i] = jt_sin((float)(i & 511) * (1.0f / 512.0f));
    for (int i = 0; i < 46; i++) { mx[i] = speck() * 124; my[i] = speck() * 32; }
    for (int i = 0; i < 2; i++) knob[i] = clamp((float)jt_pot(i) * (1.0f / 4000.0f), 0, 1);
    light = knob[0]; life = knob[1];
    settle();
    jt_audio_init(render);
    jt_usb_init();
    for (int i = 0; i < 6; i++) { held = buttons(); jt_delay_ms(8); }
    int32_t enc = jt_encoder();

    for (;;) {
        jt_delay_ms(8);
        jt_poll_escape();

        /* buttons act when let go, so OSC + SETTINGS never counts as two of them */
        uint8_t b = buttons(), pressed = (uint8_t)(b & ~held), released = (uint8_t)(held & ~b);
        held = b;
        if ((b & 1) && (b & 32)) both = true;
        if (!both) awake ^= released & 0x3F;
        if (!(b & 0x3F)) both = false;
        if (pressed & 64) { jt_irq_off(); startle(); jt_irq_on(); }

        /* touch keys: two agreeing readings to change, a few empty ones to let go */
        uint16_t bits = jt_keyboard();
        if (bits && bits == last_bits) { stable = bits; quiet = 0; }
        else if (!bits && ++quiet >= 3) stable = 0;
        last_bits = bits;
        uint16_t down = (uint16_t)(stable & ~touched);
        touched = stable;
        for (int k = 0; k < JT_KEYBOARD_KEYS; k++)
            if (down & JT_KEYBOARD_BIT(k)) {
                jt_irq_off();
                if (!stirred) { seed ^= blocks * 2654435761u; if (!seed) seed = 1; stirred = true; }   /* no two evenings alike */
                if (planted(47 + k)) lift(47 + k); else plant(47 + k);
                jt_irq_on();
            }

        /* SELECT: sink and rise. A nudge that never became a step is forgotten. */
        int32_t e = jt_encoder(), d = e - enc;
        static int32_t e_last;
        still = e == e_last ? still + 1 : 0;
        e_last = e;
        if (d >= DETENT || d <= -DETENT) {
            int s = d > 0 ? 1 : -1;
            enc += s * DETENT;
            zoom = (float)s;
            jt_irq_off(); go(depth + s); jt_irq_on();
        } else if (still > 90) enc = e;

        /* the knobs, unless a controller has spoken since they last moved */
        for (int i = 0; i < 2; i++) {
            float v = clamp((float)jt_pot(i) * (1.0f / 4000.0f), 0, 1), move = v - cc_pot[i];
            if (cc[i] >= 0 && (move > 0.03f || move < -0.03f)) cc[i] = -1;
            knob[i] += ((cc[i] >= 0 ? cc[i] : v) - knob[i]) * 0.12f;
        }
        light = knob[0]; life = knob[1];

        while (jt_midi_get(ev)) {
            int kind = ev[0] & 0x0F;
            if (kind == 9 && ev[3]) { jt_irq_off(); plant(ev[2] & 127); jt_irq_on(); }
            else if (kind == 8 || kind == 9) { jt_irq_off(); lift(ev[2] & 127); jt_irq_on(); }
            else if (kind == 0xB && (ev[2] == 74 || ev[2] == 71)) {
                int i = ev[2] == 71;
                cc[i] = (float)ev[3] * (1.0f / 127.0f);
                cc_pot[i] = clamp((float)jt_pot(i) * (1.0f / 4000.0f), 0, 1);
            }
        }

        if (++frame & 3) continue;
        int count = 0;
        uint32_t stalks = 0;
        float loudest[KINDS + 1];
        for (int i = 0; i <= KINDS; i++) loudest[i] = 0;
        jt_irq_off();
        for (int i = 0; i < VOICES; i++)
            if (voice[i].on && voice[i].env > 0.03f) {
                seen_t *q = &seen[count++];
                q->kind = voice[i].kind; q->x = voice[i].x; q->y = voice[i].y; q->e = voice[i].env;
                if (q->e > loudest[q->kind]) loudest[q->kind] = q->e;
            }
        for (int i = 0; i < NOTES; i++) if (bed[i].on) stalks |= 1u << (bed[i].note >= 47 && bed[i].note < 63 ? bed[i].note - 47 : (bed[i].note + 1) % 12);
        jt_irq_on();
        /* a light: dark while they call, lit while they wait, off when asleep */
        uint8_t l = 0;
        for (int i = 0; i < KINDS; i++) if ((awake >> i & 1) && loudest[i] < 0.3f) l |= (uint8_t)(1u << i);
        if (l != lights) { lights = l; jt_leds(l); }
        draw(seen, count, z, (float)(blocks % 3600000u) * 0.002f, big_at, stalks);
        jt_oled_flush();
    }
}

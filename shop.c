/* HATCHERY - the workshop (see shop.h) */
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "app.h"
#include "fw.h"
#include "gfx.h"
#include "log.h"
#include "shop.h"
#include "source/FIRMSHOP/engine.h"

static const uint32_t BG = RGB(0x17120e), PANEL = RGB(0x261d16), CREAM = RGB(0xf6ead6), SOFT = RGB(0xb8a48c), GLOW = RGB(0xffb347), RED = RGB(0xff8a70);
static const uint32_t TINT[SHOP_BODIES] = { RGB(0xffb347), RGB(0xb9d65c), RGB(0x6fd3c0), RGB(0xc9b4ff), RGB(0x8fc4ff), RGB(0xff9d8a), RGB(0xd9a066), RGB(0x7fb0ff), RGB(0xff9ec4), RGB(0xff7a59), RGB(0x8ff0a0), RGB(0xe0d6c4),
    RGB(0xe8c15a), RGB(0xc98a6a), RGB(0x5fd0e8), RGB(0xf08fe0), RGB(0xa8b8ff), RGB(0x9fe0b8), RGB(0xd0e060), RGB(0xffa0a0), RGB(0xff6f8f), RGB(0xbfeaff), RGB(0xf4f4e0), RGB(0xb0a8c8),
    RGB(0xd97b8a), RGB(0xd0703a), RGB(0x9a8cff), RGB(0x7fc8ff), RGB(0x78b8d8), RGB(0xf0ead0), RGB(0xffc0a8), RGB(0xff8060), RGB(0xe8dcc0), RGB(0xc0ff90),
    RGB(0xb8a080), RGB(0xe0a0ff), RGB(0xd8c8a0), RGB(0x80c8b8), RGB(0xfff0b0) };       /* a body has its own light */
enum { SLOTS = 5, ROLLS = 5 };
static const char *SORT[SLOTS] = { "BODY", "UNDER", "BEHAVIOR", "HANDS", "FACE" };
static const int MANY[SLOTS] = { SHOP_BODIES, SHOP_BODIES + 1, SHOP_BEHAVIORS, SHOP_HANDS, SHOP_FACES };
static const struct { const char *name, *what; } PART[4][SHOP_BODIES] = {
    { { "GLOW", "A warm held light, with sand underneath" }, { "SWARM", "Buzzing things that lose and find each other" },
      { "CREATURES", "Drips, croaks, bubbles, something bigger" }, { "STATIC", "A radio where your notes nearly come in" },
      { "WIRES", "Four long strings that the wind gets at" }, { "GRAINS", "A cloud of tiny pieces, from smears to dust" },
      { "EROSION", "A wave that wears away. A touch makes it whole" }, { "MAGNET", "Tones that pull together, and fall apart" },
      { "THROAT", "Voices always about to say something" }, { "CHAOS", "A note, right at the edge of weather" },
      { "BYTES", "Broken sums that turn out to be music" }, { "SKIN", "Hide or sheet metal, stretched and struck" },
      { "BOWL", "Hammered metal, rubbed around the rim" }, { "MOTOR", "Six pistons to a note, none of them well" },
      { "MODEM", "Machines talking to each other at night" }, { "FOLD", "A wave too big for its gap, bent back on itself" },
      { "STAIRS", "Always rising, never arriving" }, { "SCAN", "Weights on springs. Their shape is the sound" },
      { "RULES", "Rows of cells that decide what comes next" }, { "PULSAR", "Beats so fast they're a note, then beats again" },
      { "TEAR", "A wave that never gets to finish" }, { "ICE", "A frozen lake, shifting in the dark" },
      { "ONE BIT", "Only on or off, and somehow it's a choir" }, { "WHISPER", "People talking in the next room" },
      { "GUT", "Lumps going slowly down a wet tube" }, { "RUST", "A dry hinge that grips, then lets go" },
      { "SWALLOW", "Eats itself until it has to start over" }, { "ORRERY", "Planets that bend whatever they pass" },
      { "RAIN", "Every drop finds something that rings" }, { "TEETH", "Chatter that locks into a tone" },
      { "CHOIR OF ONE", "One voice, many slightly wrong copies" }, { "FEVER", "A small tune, and it's melting" },
      { "BONE", "Hollow and dry, tapping crooked patterns" }, { "NERVE", "Cells that fire and set off their neighbors" },
      { "FOSSIL", "It is moving. Sit with it and see" }, { "TONGUE", "A language nobody has spoken for ages" },
      { "MOTH", "Soft wings against a lampshade" }, { "TIDEWRACK", "Shells dragged back by the wave" },
      { "HALO", "What your ears do after something loud" } },
    { { "TIDES", "Every note rises and sinks on its own clock" }, { "SLIPS", "Perfectly still, until it loses its grip" },
      { "COIN TOSS", "Three coins decide each note, each beat" }, { "CALL + ANSWER", "Says something, waits, something replies" },
      { "BREATH", "All of it breathes in, holds, and lets go" }, { "WANDER", "One note at a time strolls off and comes home" },
      { "HEART", "Two beats and a wait. Sometimes it misses" }, { "MEMORY", "Repeats itself, a little wrong each time" } },
    { { "GARDENER", "Keys plant. Knobs: light, life. Buttons: layers" }, { "CONDUCTOR", "Keys play while held. Buttons: six chords" },
      { "SCULPTOR", "Knobs: nature, bend. Buttons: hold to freeze, drop" }, { "GAMBLER", "Knobs: light, life. The rest rolls dice" },
      { "STRIKER", "Buttons hit the notes. Knobs: light, nature" }, { "SLEEPER", "Plants its own notes and dreams new chords" } },
    { { "EYE", "It looks around, and widens when it's loud" }, { "SEA", "A moon, and a stone for every note" },
      { "SPECKS", "Dust that scatters when something happens" }, { "SCRIPT", "It writes, in no alphabet" },
      { "ORBITS", "A small moon for each note. High ones hurry" }, { "STRATA", "The sound settles into layers, like mud" },
      { "CELLS", "Small lives. Each sound drops in a few more" }, { "CRACKS", "It splits when it's hit, and slowly heals" } } };
static const char *HOWTO[SHOP_HANDS] = {        /* one line each: 54 letters at most */
    "Keys plant notes. SELECT: its nature. Press: startle.", "Hold keys. Buttons: chords. SELECT: up and down.",
    "Keys plant. Knobs: nature, bend. Hold the buttons.", "Keys plant. SELECT re-tunes. Press: roll everything.",
    "Keys plant, buttons strike. SELECT: how lively.", "Leave it be. SELECT: dream speed. Press: dream anew." };

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;     /* the engine: the sound thread and this one take turns */
static recipe_t r;
static char root[200], made[40], oops[120], letters[9];
static recipe_t rolls[40];                      /* where you've been: nothing good is lost to the next throw */
static int rolls_n, rolls_at, kept[SLOTS], silent, fresh;
static int row, naming, pen, touching, button_at, button_down;
static float knob[2];
static double pressed = -9, button_until, last_draw;
static uint32_t dice;

static double clock_s(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + t.tv_nsec * 1e-9; }
static uint32_t roll(uint32_t n) { dice ^= dice << 13; dice ^= dice >> 17; dice ^= dice << 5; return dice % n; }

static void new_name(void)
{
    static const char *A[] = { "MO", "LU", "VE", "THRU", "OS", "KEL", "NIM", "UM", "SOR", "HU", "PEL", "DRO", "IX", "GAU", "WEN", "ZO" };
    static const char *B[] = { "RA", "MIS", "LOW", "TH", "EN", "URN", "WICK", "KU", "OLA", "SK", "DEN", "MBER", "LL", "SSA", "VO", "NE" };
    snprintf(r.name, sizeof(r.name), "%s%s", A[roll(16)], B[roll(16)]);
}

static int get(int s) { return s == 0 ? r.part[P_BODY] : s == 1 ? r.under : r.part[s - 1]; }
static void set(int s, int v) { if (s == 1) r.under = (uint8_t)v; else r.part[s ? s - 1 : 0] = (uint8_t)v; }
static int clash(void) { return r.under == r.part[P_BODY] + 1; }         /* nothing can be under itself */
/* two of the noisy ones on top of each other is mostly mud: the dice nearly always throw again. By hand, anything goes */
static int muddy(void)
{
    static const uint8_t NOISY[] = { 3, 9, 10, 13, 14, 18, 23, 25, 29, 37 };     /* static, chaos, bytes, motor, modem, rules, whisper, rust, teeth, tidewrack */
    int n = 0;
    for (unsigned i = 0; i < sizeof(NOISY); i++) n += (r.part[P_BODY] == NOISY[i]) + (r.under == NOISY[i] + 1);
    return n > 1;
}
static void throw_all(void)
{
    do for (int i = 0; i < SLOTS; i++) if (!kept[i]) set(i, i == 1 && !roll(5) ? 0 : (int)roll((uint32_t)MANY[i])); while ((clash() || (muddy() && roll(12))) && !(kept[0] && kept[1]));
    if (clash()) r.under = 0;
}
static void note_roll(void) { rolls[rolls_at] = r; if (!rolls_n) rolls_n = 1; }
static void take_roll(int i) { rolls_at = i; r = rolls[i]; }
static void add_roll(void)
{
    if (rolls_n == 40) { memmove(rolls, rolls + 1, sizeof(recipe_t) * 39); rolls_n--; }
    rolls_at = rolls_n++;
    note_roll();
}
static int plain_name(const char *s) { for (const char *p = s; *p; p++) if (!((*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || (*p == ' ' && p != s && p[1]))) return 0; return *s && strlen(s) < 9; }

void ws_save(void)
{
    char p[260];
    if (!root[0]) return;
    snprintf(p, sizeof(p), "%s/.workshop", root);
    FILE *f = fopen(p, "w");
    if (!f) return;
    fprintf(f, "3 %d %d %d %d %d %u %.3f %.3f %s\n", r.under, r.part[0], r.part[1], r.part[2], r.part[3], r.seed, knob[0], knob[1], r.name);
    fclose(f);
}
static int recall(void)
{
    char p[260], n[12] = ""; int a[SLOTS]; uint32_t s; float x, y;
    snprintf(p, sizeof(p), "%s/.workshop", root);
    FILE *f = fopen(p, "r");
    if (!f) return 0;
    int got = fscanf(f, "3 %d %d %d %d %d %u %f %f %11[^\n]", a + 1, a, a + 2, a + 3, a + 4, &s, &x, &y, n);
    fclose(f);
    if (got != 9 || !plain_name(n) || !(x >= 0 && x <= 1 && y >= 0 && y <= 1)) return 0;
    for (int i = 0; i < SLOTS; i++) if (a[i] < 0 || a[i] >= MANY[i]) return 0;
    for (int i = 0; i < SLOTS; i++) set(i, a[i]);
    if (clash()) r.under = 0;
    r.seed = s; knob[0] = x; knob[1] = y; snprintf(r.name, sizeof(r.name), "%s", n);
    return 1;
}

static void begin(void)     /* with a chord already in the ground, so there's something to hear */
{
    pthread_mutex_lock(&lock);
    memcpy(r.magic, SHOP_MAGIC, 16);
    shop_start(&r, .5f);
    shop_knobs(knob[0], knob[1]);
    shop_note(47, 1); shop_note(54, 1); shop_note(59, 1);
    fresh = 1;
    pthread_mutex_unlock(&lock);
    touching = 0; button_down = 0;
}

void ws_open(const char *firmwares)
{
    snprintf(root, sizeof(root), "%s", firmwares);
    if (!dice) {
        dice = (uint32_t)time(NULL) * 2654435761u ^ (uint32_t)getpid();
        if (!dice) dice = 1;
        if (!recall()) {
            throw_all();
            r.seed = roll(0xffffffffu);
            knob[0] = .55f; knob[1] = .5f;
            new_name();
        }
        note_roll();
    }
    naming = 0; oops[0] = 0; row = 0;
    last_draw = clock_s();
    begin();
    nlog("the workshop is open");
}

/* a stand-in for the synth's analog filter: four soft poles, with some of the end fed back */
void ws_audio(int16_t *out, int n)
{
    static int16_t b[SHOP_BLOCK];
    static int at = SHOP_BLOCK;
    static float z[4], g = .1f, k, last, tail;
    pthread_mutex_lock(&lock);
    if (fresh) { fresh = 0; tail = last; at = SHOP_BLOCK; memset(z, 0, sizeof(z)); }     /* a new instrument: the old one is let down gently, no click */
    for (int i = 0; i < n; i++) {
        if (at >= SHOP_BLOCK) {
            shop_render(b); at = 0;
            float hz = 30 * exp2f(shop_cut());
            if (hz > 14000) hz = 14000;
            float w = tanf(3.14159f * hz / 32000), G = w / (1 + w);
            g += (G - g) * .3f; k = 4 * shop_peak();
        }
        float x = b[at++] / 32768.f, back = (1 - g) * (g * g * g * z[0] + g * g * z[1] + g * z[2] + z[3]);
        float u = tanhf((x * (1 + .4f * k) - k * back) / (1 + k * g * g * g * g));
        for (int s = 0; s < 4; s++) { float v = g * (u - z[s]); u = v + z[s]; z[s] = u + v; }
        last = u + tail; tail *= .996f;
        out[i] = (int16_t)(fmaxf(-1, fminf(1, last)) * 30000);
    }
    pthread_mutex_unlock(&lock);
}

/* ---------- making it ---------- */
static int find(const uint8_t *img, recipe_t *m)        /* the recipe inside a finished firmware, also an older one */
{
    static uint8_t p[FW_SIZE];
    uint32_t cbc[2] = { FW_IV[0], FW_IV[1] };
    fw_decrypt(img, p, FW_SIZE, cbc);
    for (int i = 0; i + (int)sizeof(recipe_t) < FW_SIZE - 16; i++) if (!memcmp(p + i, SHOP_MAGIC, 15)) {
        memcpy(m, p + i, sizeof(*m)); m->name[11] = 0;
        if (m->magic[15] < '3') m->under = 0;               /* made before there was an underneath */
        if (m->part[0] >= SHOP_BODIES || m->part[1] >= SHOP_BEHAVIORS || m->part[2] >= SHOP_HANDS || m->part[3] >= SHOP_FACES || m->under > SHOP_BODIES) return 0;
        return plain_name(m->name);
    }
    return 0;
}
int ws_ours(const uint8_t *img) { recipe_t m; return find(img, &m); }
void ws_reopen(const char *firmwares, const uint8_t *img)
{
    recipe_t m;
    ws_open(firmwares);
    if (!find(img, &m)) return;
    note_roll();
    r = m; memcpy(r.magic, SHOP_MAGIC, 16);
    add_roll(); begin();
}
void ws_discard(const char *dir)
{
    static const char *F[] = { "firmware.bin", "picture.png", "about.txt" };
    char p[400];
    for (int i = 0; i < 3; i++) { snprintf(p, sizeof(p), "%.300s/%s", dir, F[i]); unlink(p); }
    rmdir(dir); sync();
    nlog("threw away %s", dir);
}

const char *ws_stamp(uint8_t *img, const uint8_t part[4], int under, uint32_t seed, const char *name)
{
    static uint8_t p[FW_SIZE];
    const char *w = fw_check(img, FW_SIZE);
    if (w) return w;
    uint32_t cbc[2] = { FW_IV[0], FW_IV[1] }, len, sum = 0;
    fw_decrypt(img, p, FW_SIZE, cbc);
    int at = -1, seen = 0;
    for (int i = 0; i + (int)sizeof(recipe_t) < FW_SIZE - 16; i++) if (!memcmp(p + i, SHOP_MAGIC, 16)) { at = i; seen++; }
    if (seen != 1) return "FIRMSHOP and HATCHERY are different ages. Get both with X, then close and open the app";
    recipe_t m;
    memset(&m, 0, sizeof(m));
    memcpy(m.magic, SHOP_MAGIC, 16); memcpy(m.part, part, 4); m.seed = seed; m.under = (uint8_t)under; snprintf(m.name, sizeof(m.name), "%s", name);
    memcpy(p + at, &m, sizeof(m));
    memcpy(&len, p + FW_SIZE - 16, 4);
    for (uint32_t i = 0; i <= len; i++) sum += p[i];
    memcpy(p + FW_SIZE - 12, &sum, 4);
    cbc[0] = FW_IV[0]; cbc[1] = FW_IV[1];
    fw_encrypt(p, img, FW_SIZE, cbc);
    return fw_check(img, FW_SIZE);
}

static int put(const char *dir, const char *file, const void *b, size_t n)
{
    char p[400];
    snprintf(p, sizeof(p), "%s/%s", dir, file);
    FILE *f = fopen(p, "wb");
    int ok = f && fwrite(b, 1, n, f) == n && !fflush(f) && !fsync(fileno(f));
    if (f && fclose(f)) ok = 0;
    return ok;
}

/* its picture: a slice through a stone that only this seed has, with its face set in it. A plain PNG, 320 x 240, 16 colours */
#define IW 320
#define IH 240
static uint32_t crc(uint32_t c, const uint8_t *b, size_t n) { c = ~c; while (n--) { c ^= *b++; for (int k = 0; k < 8; k++) c = c >> 1 ^ (c & 1 ? 0xedb88320u : 0); } return ~c; }
static void be(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }
static size_t chunk(uint8_t *o, const char *t, const uint8_t *d, uint32_t n) { be(o, n); memcpy(o + 4, t, 4); if (n) memmove(o + 8, d, n); be(o + 8 + n, crc(0, o + 4, n + 4)); return n + 12; }
static size_t portrait(uint8_t *o)
{
    static uint8_t raw[(IW + 1) * IH], z[(IW + 1) * IH + 64];
    float cx[3], cy[3], f[3];
    uint32_t s = r.seed | 1;
    for (int i = 0; i < 3; i++) {
        s = s * 1664525u + 1013904223u; cx[i] = (float)(s >> 16) / 65536 * IW;
        s = s * 1664525u + 1013904223u; cy[i] = (float)(s >> 16) / 65536 * IH;
        s = s * 1664525u + 1013904223u; f[i] = .03f + (float)(s >> 16) / 65536 * .09f;
    }
    for (int y = 0; y < IH; y++) {
        raw[y * (IW + 1)] = 0;
        for (int x = 0; x < IW; x++) {
            float v = 0;
            for (int i = 0; i < 3; i++) v += sinf(hypotf(x - cx[i], (y - cy[i]) * 1.2f) * f[i] + 1.7f * sinf(v * 2));
            int c = (int)((v / 3 * .5f + .5f) * 11);
            int fx = x - 32, fy = y - 88;
            if (fx >= -10 && fx < 266 && fy >= -10 && fy < 74) c = fx < -8 || fx >= 264 || fy < -8 || fy >= 72 ? 12 : 13;
            if (fx >= 0 && fx < 256 && fy >= 0 && fy < 64 && (shop_screen[fx / 2 + (fy / 16) * 128] >> (fy / 2 % 8) & 1)) c = 14;
            raw[y * (IW + 1) + 1 + x] = (uint8_t)c;
        }
    }
    size_t n = 0, at = 0, left = sizeof(raw);
    z[n++] = 0x78; z[n++] = 1;
    while (left) {
        unsigned k = left > 65535 ? 65535 : (unsigned)left;
        left -= k;
        z[n++] = !left; z[n++] = (uint8_t)k; z[n++] = (uint8_t)(k >> 8); z[n++] = (uint8_t)~k; z[n++] = (uint8_t)(~k >> 8);
        memcpy(z + n, raw + at, k); n += k; at += k;
    }
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < sizeof(raw); i++) { a = (a + raw[i]) % 65521; b = (b + a) % 65521; }
    be(z + n, b << 16 | a); n += 4;
    uint8_t head[13] = { 0 }, pal[48];
    be(head, IW); be(head + 4, IH); head[8] = 8; head[9] = 3;
    for (int i = 0; i < 16; i++) {
        uint32_t c = i < 12 ? mix(r.under ? mix(BG, TINT[r.under - 1], 110) : BG, TINT[r.part[0]], i * 17) : i == 12 ? TINT[r.part[0]] : i == 13 ? RGB(0x07090b) : RGB(0xe9fbff);
        pal[i * 3] = (uint8_t)(c >> 16); pal[i * 3 + 1] = (uint8_t)(c >> 8); pal[i * 3 + 2] = (uint8_t)c;
    }
    memcpy(o, "\x89PNG\r\n\x1a\n", 8);
    size_t l = 8;
    l += chunk(o + l, "IHDR", head, 13); l += chunk(o + l, "PLTE", pal, 48); l += chunk(o + l, "IDAT", z, (uint32_t)n); l += chunk(o + l, "IEND", NULL, 0);
    return l;
}

static int make(void)
{
    static uint8_t png[(IW + 1) * IH + 400];
    char p[300], dir[300], part[300], txt[400];
    Fw f;
    struct stat st;
    memset(&f, 0, sizeof(f));
    snprintf(f.bin, sizeof(f.bin), "%s/FIRMSHOP/firmshop.bin", root); f.bins = 1;
    const char *w;
    if (stat(f.bin, &st)) { snprintf(oops, sizeof(oops), "The workshop's own firmware isn't here yet. Press B, then X to get it."); return 0; }
    uint8_t *img = fw_load(&f, &w);
    if (img) w = ws_stamp(img, r.part, r.under, r.seed, r.name);
    if (w) { snprintf(oops, sizeof(oops), "%s.", w); free(img); return 0; }
    /* never on top of something that's there already */
    snprintf(made, sizeof(made), "%s", r.name);
    for (int i = 2; snprintf(dir, sizeof(dir), "%s/%s", root, made), !stat(dir, &st); i++) {
        if (i > 99) { snprintf(oops, sizeof(oops), "There are too many called that."); free(img); return 0; }
        snprintf(made, sizeof(made), "%s %d", r.name, i);
    }
    snprintf(part, sizeof(part), "%s/.making", root);
    mkdir(part, 0755);
    int n = snprintf(txt, sizeof(txt), "%s\n%s%s%s, %s, %s, %s.\n%s\n", made, PART[0][r.part[0]].name, r.under ? " over " : "", r.under ? PART[0][r.under - 1].name : "", PART[1][r.part[1]].name, PART[2][r.part[2]].name, PART[3][r.part[3]].name, HOWTO[r.part[2]]);
    int ok = put(part, "firmware.bin", img, FW_SIZE) && put(part, "picture.png", png, portrait(png)) && put(part, "about.txt", txt, (size_t)n) && !rename(part, dir);
    free(img);
    if (!ok) {
        static const char *F[] = { "firmware.bin", "picture.png", "about.txt" };
        for (int i = 0; i < 3; i++) { snprintf(p, sizeof(p), "%.250s/%s", part, F[i]); unlink(p); }
        rmdir(part);
        snprintf(oops, sizeof(oops), "The card won't take it. Is it full?");
        return 0;
    }
    ws_save(); note_roll();
    sync();
    nlog("made %s: %d over %d, %d %d %d, seed %u", made, r.part[0], r.under - 1, r.part[1], r.part[2], r.part[3], r.seed);
    return 1;
}
const char *ws_made(void) { return made; }

/* ---------- buttons ---------- */
static const char ABC[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
void ws_silent(int yes) { silent = yes; }
int ws_repeats(int b) { return naming ? b == B_LEFT || b == B_RIGHT || b == B_UP || b == B_DOWN : b >= B_L1 && b <= B_R2; }

int ws_press(int b)
{
    if (naming) {
        const char *c = strchr(ABC, letters[pen]);
        int i = c ? (int)(c - ABC) : 0, n = (int)sizeof(ABC) - 1;
        if (b == B_UP) letters[pen] = ABC[(i + 1) % n];
        if (b == B_DOWN) letters[pen] = ABC[(i + n - 1) % n];
        if (b == B_LEFT && pen) pen--;
        if (b == B_RIGHT && pen < 7) pen++;
        if (b == B_Y) { new_name(); snprintf(letters, sizeof(letters), "%-8.8s", r.name); pen = 0; }
        if (b == B_B) { naming = 0; oops[0] = 0; }
        if (b == B_A) {
            char t[9]; int k = 0;
            for (int j = 0; j < 8; j++) if (letters[j] != ' ' || (k && t[k - 1] != ' ')) t[k++] = letters[j];
            while (k && t[k - 1] == ' ') k--;
            t[k] = 0;
            if (k) snprintf(r.name, sizeof(r.name), "%s", t);
            oops[0] = 0;
            if (make()) return WS_MADE;
        }
        return WS_STAY;
    }
    if (b == B_B) { nlog("the workshop is closed"); note_roll(); ws_save(); return WS_CLOSE; }
    if (b == B_UP) row = (row + SLOTS) % (SLOTS + 1);
    if (b == B_DOWN) row = (row + 1) % (SLOTS + 1);
    if ((b == B_LEFT || b == B_RIGHT) && row < SLOTS) {
        do set(row, (get(row) + (b == B_LEFT ? MANY[row] - 1 : 1)) % MANY[row]); while (row == 1 && clash());
        if (clash()) r.under = 0;
        begin();
    }
    if ((b == B_LEFT || b == B_RIGHT) && row == ROLLS) {
        int to = rolls_at + (b == B_LEFT ? -1 : 1);
        if (to >= 0 && to < rolls_n) { note_roll(); take_roll(to); begin(); }
    }
    if (b == B_Y) {
        note_roll();
        throw_all();                            /* with everything kept: the same parts, a different one of them */
        r.seed = roll(0xffffffffu); new_name(); add_roll(); begin();
    }
    if (b == B_A) { snprintf(letters, sizeof(letters), "%-8.8s", r.name); pen = 0; naming = 1; }
    pthread_mutex_lock(&lock);
    if (b >= B_L1 && b <= B_R2) {
        float *k = &knob[b >= B_L2];
        *k = fmaxf(0, fminf(1, *k + (b == B_L1 || b == B_L2 ? -.05f : .05f)));
        shop_knobs(knob[0], knob[1]);
    }
    if (b == B_X) { if (touching) shop_note(touching, 0); touching = 47 + (int)roll(16); shop_note(touching, 1); }
    if (b == B_SELECT && row < SLOTS) kept[row] = !kept[row];
    if (b == B_START) {
        if (button_down) shop_button(button_down - 1, 0);
        button_down = 0;
        if (button_at == 6) { shop_press(); button_at = 0; pressed = clock_s(); }      /* six buttons, then SELECT itself */
        else { button_down = ++button_at; button_until = clock_s() + .7; shop_button(button_down - 1, 1); }
    }
    pthread_mutex_unlock(&lock);
    return WS_STAY;
}

void ws_tick(void)
{
    if (button_down && clock_s() > button_until) {
        pthread_mutex_lock(&lock); shop_button(button_down - 1, 0); pthread_mutex_unlock(&lock);
        button_down = 0;
    }
}

/* ---------- drawing ---------- */
static void mid(int y, int f, uint32_t c, const char *s) { g_text((SW - g_text_w(f, s)) / 2, y, f, c, 1, s); }
static void dial(int x, int y, float v, uint32_t c)
{
    float a = (-.375f + .75f * v) * 6.2832f;
    g_disc(x, y, 38, PANEL, 1); g_ring(x, y, 38, 3, SOFT, .7f);
    g_line(x + sinf(a) * 12, y - cosf(a) * 12, x + sinf(a) * 33, y - cosf(a) * 33, 6, c, 1);
}

void ws_draw(void)
{
    uint32_t c = TINT[r.part[0]];
    double now = clock_s();
    pthread_mutex_lock(&lock);
    shop_draw((float)fmin(.1, now - last_draw));
    int lights = shop_lights();
    pthread_mutex_unlock(&lock);
    last_draw = now;
    g_text(36, 10, T_BIG, GLOW, 1, "FIRMSHOP");
    if (!naming) g_text(SW - 36 - g_text_w(T_MID, r.name), 26, T_MID, c, 1, r.name);
    /* its face, six dots to one */
    g_rect(120, 88, 784, 208, RGB(0x07090b), 1);
    for (int i = 0; i < 512; i++) for (int y = 0; y < 8; y++) if (shop_screen[i] >> y & 1) g_rect(128 + (i & 127) * 6, 96 + ((i >> 7) * 8 + y) * 6, 5, 5, RGB(0xe9fbff), 1);
    dial(62, 150, knob[0], c); dial(SW - 62, 150, knob[1], c);
    for (int i = 0; i < 6; i++) { int x = (i < 3 ? 34 : SW - 90) + i % 3 * 28; g_disc(x, 232, 9, lights >> i & 1 ? c : PANEL, 1); if (button_down == i + 1) g_ring(x, 232, 13, 2, CREAM, 1); }

    if (naming) {
        mid(330, T_MID, CREAM, "What is it called?");
        for (int i = 0; i < 8; i++) {
            int x = 96 + i * 104;
            char l[2] = { letters[i], 0 };
            g_rect(x, 400, 94, 110, PANEL, 1);
            if (i == pen) g_rect(x, 502, 94, 8, c, 1);
            g_text(x + (94 - g_text_w(T_BIG, l)) / 2, 420, T_BIG, i == pen ? CREAM : SOFT, 1, l);
        }
        if (oops[0]) {      /* two lines at most */
            char a[121]; int cut = (int)strlen(oops);
            snprintf(a, sizeof(a), "%s", oops);
            while (cut && g_text_w(T_SMALL, a) > SW - 80) { while (cut && a[--cut] != ' '); a[cut] = 0; }
            mid(560, T_SMALL, RED, a);
            if (oops[cut]) mid(600, T_SMALL, RED, oops + cut + 1);
        }
        g_rect(0, SH - 62, SW, 62, PANEL, 1); mid(SH - 50, T_MID, CREAM, "A make it    Y another name    B back");
        return;
    }
    if (now - pressed < .3) { g_ring(62, 150, 46, 3, CREAM, 1); g_ring(SW - 62, 150, 46, 3, CREAM, 1); }
    /* only the slot you're on says what it is: less to read */
    for (int i = 0, y = 304; i <= SLOTS; i++) {
        int on = i == row, p = i < SLOTS ? get(i) : 0, h = on ? 90 : 50, ty = on ? y + 4 : y + 5, q = i ? i - 1 : 0;
        const char *name = "", *what = "Left goes back to one you liked";
        if (i == 1 && !p) { name = "NOTHING"; what = "Just the one sound"; }
        else if (i == 1) { name = PART[0][p - 1].name; what = "It rises when you push, or leave it alone"; }
        else if (i < SLOTS) { name = PART[q][p].name; what = PART[q][p].what; }
        char s[40];
        if (on) { g_rect(24, y, SW - 48, h, PANEL, 1); g_rect(24, y, 8, h, c, 1); }
        g_text(48, ty + 8, T_SMALL, on ? c : SOFT, 1, i < SLOTS ? SORT[i] : "ROLLS");
        if (i < SLOTS) snprintf(s, sizeof(s), "%s", name); else snprintf(s, sizeof(s), "%d of %d", rolls_at + 1, rolls_n);
        g_text(252, ty, T_MID, on ? CREAM : i == 1 && p ? TINT[p - 1] : SOFT, 1, s);
        if (on) g_text(252, y + 50, T_SMALL, SOFT, 1, what);
        if (i < SLOTS) for (int k = 0; k < MANY[i]; k++) g_disc(SW - 60 - (MANY[i] - 1 - k) * (MANY[i] > 16 ? 8 : 22), ty + 20, k == p ? 7 : MANY[i] > 16 ? 2 : 4, k == p ? c : SOFT, on ? 1 : .6f);
        if (i < SLOTS && kept[i]) g_text(SW - 490, ty + 8, T_SMALL, c, 1, "kept");
        y += h;
    }
    if (silent) mid(660, T_SMALL, RED, "The Brick gave me no speaker. Close HATCHERY and open it again.");
    else mid(660, T_SMALL, SOFT, "X a key    L R knobs    START its buttons    SELECT keep this part");
    g_rect(0, SH - 62, SW, 62, PANEL, 1); mid(SH - 50, T_MID, CREAM, "Y dice      A make it      B back");
}

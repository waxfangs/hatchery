/* HATCHERY - firmware files (see fw.h) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <dirent.h>
#include <sys/stat.h>
#include "fw.h"
#include "log.h"

/* ---------- Speck-64/128 in CBC mode, as the synth's update mode undoes it ---------- */
const uint32_t FW_IV[2] = { 0x11223344, 0x55667788 };
static uint32_t ror(uint32_t v, int n) { return v >> n | v << (32 - n); }
static uint32_t rol(uint32_t v, int n) { return v << n | v >> (32 - n); }
static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static void wr32(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i)); }

void fw_decrypt(const uint8_t *in, uint8_t *out, int n, uint32_t cbc[2])
{
    const uint8_t *key = (const uint8_t *)FW_KEY;
    uint32_t rk[27], k = rd32(key), l[3] = { rd32(key + 4), rd32(key + 8), rd32(key + 12) };
    for (uint32_t i = 0; i < 27; i++) {
        rk[i] = k;
        l[i % 3] = (ror(l[i % 3], 8) + k) ^ i;
        k = rol(k, 3) ^ l[i % 3];
    }
    for (int at = 0; at + 8 <= n; at += 8) {
        uint32_t cy = rd32(in + at), cx = rd32(in + at + 4), y = cy, x = cx;
        for (int i = 26; i >= 0; i--) { y = ror(y ^ x, 3); x = rol((x ^ rk[i]) - y, 8); }
        wr32(out + at, y ^ cbc[0]);
        wr32(out + at + 4, x ^ cbc[1]);
        cbc[0] = cy; cbc[1] = cx;
    }
}

void fw_encrypt(const uint8_t *in, uint8_t *out, int n, uint32_t cbc[2])
{
    const uint8_t *key = (const uint8_t *)FW_KEY;
    uint32_t rk[27], k = rd32(key), l[3] = { rd32(key + 4), rd32(key + 8), rd32(key + 12) };
    for (uint32_t i = 0; i < 27; i++) {
        rk[i] = k;
        l[i % 3] = (ror(l[i % 3], 8) + k) ^ i;
        k = rol(k, 3) ^ l[i % 3];
    }
    for (int at = 0; at + 8 <= n; at += 8) {
        uint32_t y = rd32(in + at) ^ cbc[0], x = rd32(in + at + 4) ^ cbc[1];
        for (int i = 0; i < 27; i++) { x = (ror(x, 8) + y) ^ rk[i]; y = rol(y, 3) ^ x; }
        wr32(out + at, cbc[0] = y);
        wr32(out + at + 4, cbc[1] = x);
    }
}

static int has(const uint8_t *p, int n, const char *s)
{
    int l = (int)strlen(s);
    for (int i = 0; i + l <= n; i++) if (!memcmp(p + i, s, (size_t)l)) return 1;
    return 0;
}

const char *fw_check(const uint8_t *img, long size)
{
    static uint8_t p[FW_SIZE];
    if (size != FW_SIZE) return "wrong size, not a JT-4000 firmware";
    uint32_t cbc[2] = { FW_IV[0], FW_IV[1] };
    fw_decrypt(img, p, FW_SIZE, cbc);
    const uint8_t *t = p + FW_SIZE - 16;
    uint32_t len = rd32(t), sum = rd32(t + 4), got = 0;
    if (memcmp(t + 8, "\xac\xef\xac\xef", 4)) return "damaged, or not a JT-4000 firmware";
    if (len < 0x10000 || len > FW_SIZE - 16) return "damaged (its length is wrong)";
    for (uint32_t i = 0; i <= len; i++) got += p[i];
    if (got != sum) return "damaged (its checksum is wrong)";
    for (uint32_t i = len + 1; i < FW_SIZE - 16; i++) if (p[i]) return "damaged (bytes after its end)";
    uint32_t sp = rd32(p), start = rd32(p + 4);
    if (sp < 0x20000008 || sp > 0x20007ff8) return "built wrong, it would not start";
    if (start < 0x08008000 || start >= 0x08020000 || !(start & 1)) return "built wrong, it would not start";
    if (has(p, FW_SIZE, "JT-4000M MICRO")) return "made for the JT-4000M, a different synth";
    return NULL;
}

uint8_t *fw_load(const Fw *f, const char **why)
{
    static char msg[80];
    *why = NULL;
    if (f->bins == 0) { *why = "there is no .bin file in its folder yet"; return NULL; }
    if (f->bins > 1) { *why = "there is more than one .bin file in its folder"; return NULL; }
    FILE *h = fopen(f->bin, "rb");
    if (!h) { *why = "the card would not open it"; return NULL; }
    uint8_t *b = malloc(FW_SIZE + 1);
    long n = b ? (long)fread(b, 1, FW_SIZE + 1, h) : 0;
    int bad = ferror(h);
    fclose(h);
    if (!b || bad) { free(b); *why = "the card would not read it"; return NULL; }
    const char *w = fw_check(b, n);
    if (w) { snprintf(msg, sizeof(msg), "%s", w); *why = msg; free(b); return NULL; }
    return b;
}

/* ---------- the shelf: one folder each ---------- */
Fw shelf[FW_MAX];
int shelf_n;

static int ends(const char *s, const char *e) { size_t a = strlen(s), b = strlen(e); return a > b && !strcasecmp(s + a - b, e); }

/* letters the app can draw: anything else becomes a space, and runs of spaces become one */
static void tidy(char *out, size_t size, const char *s)
{
    size_t n = 0;
    if (!strncmp(s, "\xef\xbb\xbf", 3)) s += 3;                       /* Notepad's invisible mark */
    for (; *s && n + 1 < size; s++) {
        unsigned char c = (unsigned char)*s;
        char o = c > 32 && c < 127 ? (char)c : 0;
        if (c == 0xe2 && (unsigned char)s[1] == 0x80 && s[2]) {     /* curly quotes and long dashes */
            unsigned char d = (unsigned char)s[2];
            o = d == 0x98 || d == 0x99 ? '\'' : d == 0x9c || d == 0x9d ? '"' : d == 0x93 || d == 0x94 ? '-' : 0;
            s += 2;
        }
        if (o) out[n++] = o; else if (n && out[n - 1] != ' ' && (c <= 32 || c == 0xe2)) out[n++] = ' ';
    }
    while (n && out[n - 1] == ' ') n--;
    out[n] = 0;
}

static int by_name(const void *a, const void *b) { return strcasecmp(((const Fw *)a)->dir, ((const Fw *)b)->dir); }

int shelf_scan(const char *root)
{
    static Fw next[FW_MAX];
    int n = 0;
    memset(next, 0, sizeof(next));
    DIR *d = opendir(root);
    struct dirent *e;
    while (d && n < FW_MAX && (e = readdir(d))) {
        if (e->d_name[0] == '.' || strlen(e->d_name) > 120) continue;
        Fw *f = &next[n];
        memset(f, 0, sizeof(*f));
        char dir[300];
        snprintf(dir, sizeof(dir), "%.170s/%.120s", root, e->d_name);
        struct stat st;
        if (stat(dir, &st) || !S_ISDIR(st.st_mode)) continue;
        memcpy(f->dir, dir, sizeof(dir));
        char txt[600] = "";
        DIR *in = opendir(dir);
        struct dirent *g;
        while (in && (g = readdir(in))) {
            const char *s = g->d_name;
            if (s[0] == '.' || strlen(s) > 250) continue;           /* (a Mac's ._files too) */
            if (ends(s, ".bin")) { f->bins++; snprintf(f->bin, sizeof(f->bin), "%s/%s", dir, s); }
            else if (ends(s, ".png") || ends(s, ".jpg") || ends(s, ".jpeg")) { if (!f->pic[0] || strcasecmp(s, strrchr(f->pic, '/') + 1) < 0) snprintf(f->pic, sizeof(f->pic), "%s/%s", dir, s); }
            else if (ends(s, ".txt")) { if (!txt[0] || !strcasecmp(s, "about.txt")) snprintf(txt, sizeof(txt), "%s/%s", dir, s); }
        }
        if (in) closedir(in);
        /* about.txt: the name, then one or two lines */
        FILE *h = txt[0] ? fopen(txt, "r") : NULL;
        char line[400], t[120];
        int got = 0;
        while (h && got < 3 && fgets(line, sizeof(line), h)) {
            tidy(t, sizeof(t), line);
            if (!t[0]) continue;
            if (got == 0) snprintf(f->name, sizeof(f->name), "%.63s", t); else snprintf(f->text[got - 1], sizeof(f->text[0]), "%.79s", t);
            got++;
        }
        if (h) fclose(h);
        if (!f->name[0]) tidy(f->name, sizeof(f->name), e->d_name);
        n++;
    }
    if (d) closedir(d);
    qsort(next, (size_t)n, sizeof(next[0]), by_name);
    if (n == shelf_n && !memcmp(next, shelf, sizeof(next[0]) * (size_t)n)) return 0;
    memcpy(shelf, next, sizeof(next));
    shelf_n = n;
    nlog("firmwares on the card: %d", n);
    for (int i = 0; i < n; i++) nlog("  %s%s%s", shelf[i].name, shelf[i].bins == 1 ? "" : shelf[i].bins ? " (more than one .bin!)" : " (no .bin yet)", shelf[i].pic[0] ? "" : " (no picture)");
    return 1;
}

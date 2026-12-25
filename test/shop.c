/* PC-only: the workshop, buttons and all.  ./shoptest firmshop.bin shots-folder */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "../app.h"
#include "../fw.h"
#include "../gfx.h"
#include "../jt.h"
#include "../net.h"
#include "../shop.h"
#include "../source/FIRMSHOP/engine.h"
#define OK(x) do { checks++; if (!(x)) { printf("FAILED line %d: %s\n", __LINE__, #x); bad++; } } while (0)
static int checks, bad;
static const char *to;
int net_get(const char *h, const char *p, unsigned char **b, long *n, long m, atomic_long *c, atomic_int *s) { (void)h; (void)p; (void)b; (void)n; (void)m; (void)c; (void)s; return N_OFFLINE; }
static int peak;
static void hear(int ms) { int16_t b[320]; peak = 0; for (; ms > 0; ms -= 10) { ws_audio(b, 320); for (int i = 0; i < 320; i++) if (abs(b[i]) > peak) peak = abs(b[i]); if (ms % 40 < 10) { app_tick(); app_draw(); } } }
static void shot(const char *n)
{
    char p[300];
    app_draw(); snprintf(p, sizeof(p), "%s/%s.ppm", to, n);
    FILE *f = fopen(p, "wb");
    if (!f) return;
    fprintf(f, "P6 %d %d 255\n", SW, SH);
    for (int i = 0; i < SW * SH; i++) { fputc(px[i] >> 16 & 255, f); fputc(px[i] >> 8 & 255, f); fputc(px[i] & 255, f); }
    fclose(f);
}
static void bench(const char *dir, char *out) { char p[300]; snprintf(p, sizeof(p), "%s/.workshop", dir); FILE *f = fopen(p, "r"); out[0] = 0; if (f) { if (!fgets(out, 200, f)) out[0] = 0; fclose(f); } }
static void nap(void) { usleep(700000); }
int main(int c, char **v)
{
    if (c < 3) return 1;
    to = v[2]; px = malloc(SW * SH * 4);
    char dir[] = "/tmp/shop-XXXXXX", p[300], q[700];
    OK(mkdtemp(dir));
    app_start(dir); nap(); app_press(B_Y); OK(app_screen() == S_SHOP);
    hear(1500); OK(peak > 1500);
    app_press(B_A); app_press(B_A); OK(app_screen() == S_SHOP); shot("w0-missing"); app_press(B_B);     /* no FIRMSHOP on the card yet */
    app_press(B_B); OK(app_screen() == S_LIST);
    snprintf(p, sizeof(p), "%s/FIRMSHOP", dir); mkdir(p, 0755);
    snprintf(q, sizeof(q), "cp '%s' %s/firmshop.bin", v[1], p); OK(!system(q));
    app_press(B_Y);
    for (int i = 0; i < 40; i++) { app_press(B_Y); app_press(B_X); app_press(B_R1); app_press(B_L2); hear(700); app_press(B_SELECT); app_press(B_START); hear(100); if (i % 13 == 0) { char n[20]; snprintf(n, sizeof(n), "w1-dice%d", i); hear(2500); shot(n); } }
    app_press(B_DOWN); app_press(B_RIGHT); hear(300);
    app_press(B_A); app_press(B_UP); app_press(B_RIGHT); app_press(B_RIGHT); shot("w2-name");
    app_press(B_A); OK(app_screen() == S_INFO); shot("w3-made"); OK(shelf_n == 2);
    app_press(B_B); shot("w4-list");
    const char *w; int mine = -1;
    for (int i = 0; i < shelf_n; i++) if (!strstr(shelf[i].dir, "/FIRMSHOP")) mine = i;
    OK(mine >= 0);
    uint8_t *img = mine >= 0 ? fw_load(&shelf[mine], &w) : NULL; OK(img);
    if (img) {                                  /* the recipe is in there, and only the recipe and the sum differ */
        static uint8_t a[FW_SIZE], b[FW_SIZE], t[FW_SIZE];
        uint32_t k[2] = { FW_IV[0], FW_IV[1] }; fw_decrypt(img, a, FW_SIZE, k);
        FILE *f = fopen(v[1], "rb"); OK(f && fread(t, 1, FW_SIZE, f) == FW_SIZE); if (f) fclose(f);
        k[0] = FW_IV[0]; k[1] = FW_IV[1]; fw_decrypt(t, b, FW_SIZE, k);
        int d = 0; for (int i = 0; i < FW_SIZE; i++) d += a[i] != b[i];
        OK(d > 2 && d <= 28);
        static const uint8_t part[4] = { 23, 7, 5, 7 };
        OK(!ws_stamp(img, part, 8, 5, "AGAIN"));   /* a made one can be made over */
        img[5000] ^= 1; OK(ws_stamp(img, part, 8, 5, "X"));
        free(img);
    }
    /* back on the bench, changed, and the first one stays */
    for (int i = 0; i < shelf_n; i++) app_press(B_UP);
    app_press(B_A); app_draw(); OK(app_screen() == S_INFO); app_press(B_Y);
    OK(app_screen() == S_SHOP); hear(400); shot("w5-reopened"); app_press(B_B);
    /* a kept part survives the dice; going back brings the earlier roll back exactly */
    char was[200], now[200];
    app_press(B_Y); app_press(B_B); bench(dir, was);
    app_press(B_Y); app_press(B_SELECT); shot("w6-kept");
    for (int i = 0; i < 12; i++) { app_press(B_Y); hear(60); app_press(B_B); bench(dir, now); OK(strcmp(now, was)); { int u, a, v2, a2; sscanf(was, "3 %d %d", &u, &a); OK(sscanf(now, "3 %d %d", &v2, &a2) == 2 && a == a2 && v2 != a2 + 1); } app_press(B_Y); }
    app_press(B_SELECT); app_press(B_UP);
    for (int i = 0; i < 12; i++) { app_press(B_LEFT); hear(20); }
    shot("w7-rolls"); app_press(B_B); bench(dir, now); OK(!strcmp(now, was));
    /* what's on the bench is remembered */
    snprintf(q, sizeof(q), "%s/.workshop", dir); OK(!access(q, R_OK));
    /* the same name again: beside it, never over it */
    app_press(B_Y); app_press(B_A); app_press(B_A); OK(app_screen() == S_INFO); OK(shelf_n == 3); shot("w8-made");
    app_press(B_X); OK(app_screen() == S_INFO); shot("w9-sure"); app_press(B_B); OK(app_screen() == S_INFO); app_press(B_X); app_press(B_X); OK(app_screen() == S_LIST); OK(shelf_n == 2);
    snprintf(q, sizeof(q), "rm -r %s", dir); OK(!system(q));
    printf("workshop: %d checks, %d bad\n", checks, bad);
    return bad != 0;
}

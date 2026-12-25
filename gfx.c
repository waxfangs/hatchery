/* HATCHERY - drawing in memory (see gfx.h) */
#include <math.h>
#include "gfx.h"
#include "fonts.h"

uint32_t *px;

uint32_t mix(uint32_t a, uint32_t b, int k)
{
    uint32_t rb = ((a & 0xff00ff) * (256 - k) + (b & 0xff00ff) * k) >> 8 & 0xff00ff;
    uint32_t g = ((a & 0xff00) * (256 - k) + (b & 0xff00) * k) >> 8 & 0xff00;
    return 0xff000000u | rb | g;
}

void g_fill(uint32_t c) { for (int i = 0; i < SW * SH; i++) px[i] = c; }

void g_dot(int x, int y, uint32_t c, float a)
{
    if ((unsigned)x >= SW || (unsigned)y >= SH || a <= 0) return;
    px[y * SW + x] = mix(px[y * SW + x], c, a >= 1 ? 256 : (int)(a * 256));
}

void g_rect(int x, int y, int w, int h, uint32_t c, float a)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > SW) w = SW - x;
    if (y + h > SH) h = SH - y;
    int k = a >= 1 ? 256 : (int)(a * 256);
    for (int j = 0; j < h; j++) { uint32_t *p = px + (y + j) * SW + x; for (int i = 0; i < w; i++) p[i] = mix(p[i], c, k); }
}

void g_disc(float cx, float cy, float r, uint32_t c, float a)
{
    for (int y = (int)(cy - r - 1); y <= cy + r + 1; y++) for (int x = (int)(cx - r - 1); x <= cx + r + 1; x++) {
        float k = r + .5f - hypotf(x - cx, y - cy);
        if (k > 0) g_dot(x, y, c, a * (k > 1 ? 1 : k));
    }
}

void g_ring(float cx, float cy, float r, float w, uint32_t c, float a)
{
    float o = r + w / 2 + 1, in = r - w / 2 - 1;
    for (int y = (int)(cy - o); y <= cy + o; y++) {
        float dy = y - cy, h = o * o - dy * dy;
        if (h < 0) continue;
        float xo = sqrtf(h), q = in > 0 ? in * in - dy * dy : -1, xi = q > 0 ? sqrtf(q) : 0;
        for (int side = -1; side <= 1; side += 2)
            for (int i = (int)xi; i <= (int)xo + 1; i++) {
                if (side > 0 && i == 0) continue;
                int x = (int)floorf(cx) + side * i;
                float k = w / 2 + .5f - fabsf(hypotf(x - cx, dy) - r);
                if (k > 0) g_dot(x, y, c, a * (k > 1 ? 1 : k));
            }
    }
}

void g_line(float x0, float y0, float x1, float y1, float w, uint32_t c, float a)
{
    float dx = x1 - x0, dy = y1 - y0, l = hypotf(dx, dy), r = w / 2;
    if (l < .01f) { g_disc(x0, y0, r, c, a); return; }
    int steep = fabsf(dy) > fabsf(dx);
    float ma = steep ? dy : dx;
    if (ma < 0) { float t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; dx = -dx; dy = -dy; }
    float slope = steep ? dx / dy : dy / dx, reach = (r + 1) * l / fabsf(ma);
    int from = (int)floorf(steep ? y0 : x0), to = (int)ceilf(steep ? y1 : x1);
    for (int m = from; m <= to; m++) {
        float mid = steep ? x0 + (m - y0) * slope : y0 + (m - x0) * slope;
        for (int n = (int)floorf(mid - reach); n <= (int)ceilf(mid + reach); n++) {
            float X = steep ? n : m, Y = steep ? m : n;
            float t = ((X - x0) * dx + (Y - y0) * dy) / (l * l);
            t = t < 0 ? 0 : t > 1 ? 1 : t;
            float k = r + .5f - hypotf(X - x0 - t * dx, Y - y0 - t * dy);
            if (k > 0) g_dot((int)X, (int)Y, c, a * (k > 1 ? 1 : k));
        }
    }
}

int g_text_w(int f, const char *s) { int w = 0; for (; *s; s++) if (*s >= 32 && *s < 127) w += FONTS[f].g[*s - 32].adv; return w; }
int g_text_h(int f) { return FONTS[f].h; }

int g_text(int x, int y, int f, uint32_t c, float a, const char *s)
{
    const Font *F = &FONTS[f];
    int x0 = x;
    for (; *s; s++) {
        if (*s < 32 || *s > 126) continue;
        const Glyph *g = &F->g[*s - 32];
        const unsigned char *p = F->px + g->at;
        for (int j = 0; j < F->h; j++) for (int i = 0; i < g->w; i++, p++) if (*p) g_dot(x + g->ox + i, y + j, c, a * *p / 255.f);
        x += g->adv;
    }
    return x - x0;
}

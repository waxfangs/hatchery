/* HATCHERY - drawing in memory, 1024 x 768, one ARGB word a dot */
#ifndef GFX_H
#define GFX_H
#include <stdint.h>
#define SW 1024
#define SH 768
extern uint32_t *px;                              /* what's drawn on now */
#define RGB(h) (0xff000000u | (h))
uint32_t mix(uint32_t a, uint32_t b, int k);      /* k 0..256 */
void g_fill(uint32_t c);
void g_rect(int x, int y, int w, int h, uint32_t c, float a);
void g_dot(int x, int y, uint32_t c, float a);
void g_disc(float cx, float cy, float r, uint32_t c, float a);
void g_ring(float cx, float cy, float r, float w, uint32_t c, float a);
void g_line(float x0, float y0, float x1, float y1, float w, uint32_t c, float a);
int  g_text(int x, int y, int font, uint32_t c, float a, const char *s);   /* y: the top. Returns the width */
int  g_text_w(int font, const char *s);
int  g_text_h(int font);
enum { T_BIG, T_MID, T_SMALL };
#endif

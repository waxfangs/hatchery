/* ./stamp firmshop.bin body behavior hands face under out.bin   (under: 0 nothing, or a body plus 1) */
#include <stdio.h>
#include <stdlib.h>
#include "../fw.h"
#include "../shop.h"
int main(int c, char **v)
{
    static uint8_t img[FW_SIZE + 1];
    uint8_t p[4];
    FILE *f = c == 8 ? fopen(v[1], "rb") : NULL;
    if (!f || fread(img, 1, sizeof(img), f) != FW_SIZE) { puts("no such firmware"); return 1; }
    fclose(f);
    for (int i = 0; i < 4; i++) p[i] = (uint8_t)atoi(v[2 + i]);
    const char *w = ws_stamp(img, p, atoi(v[6]), 77, "TEST");
    if (!w) w = fw_check(img, FW_SIZE);
    if (w) { puts(w); return 1; }
    f = fopen(v[7], "wb");
    return !f || fwrite(img, 1, FW_SIZE, f) != FW_SIZE || fclose(f);
}

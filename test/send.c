/* sends one firmware with the app's own code, no screens. ./send firmware.bin. For the tests on a real Linux system */
#include <stdio.h>
#include <stdlib.h>
#include "../fw.h"
#include "../jt.h"
#include "../log.h"
int main(int c, char **v)
{
    static uint8_t b[FW_SIZE + 1];
    FILE *f = c > 1 ? fopen(v[1], "rb") : NULL;
    if (!f) return 90;
    const char *w = fw_check(b, (long)fread(b, 1, sizeof(b), f));
    if (w) { printf("not sending: %s\n", w); return 91; }
    if (c > 2) { printf("%s: good\n", v[1]); return 0; }       /* only checking */
    nlog_open("send-log.txt");
    jt_send(b);
    while (jt_busy()) nap(.05);
    printf("result %d, %d bytes\n", jt_result(), jt_sent());
    return jt_result();
}

/* see jtsim.h */
#include <stdio.h>
#include <string.h>
#include "jtsim.h"
#include "../fw.h"
enum { IDLE, ERASE, ADDR, DATA };

void jtsim_power(JtSim *s) { s->cbc[0] = FW_IV[0]; s->cbc[1] = FW_IV[1]; s->state = IDLE; s->frozen = 0; s->started = 0; }

int jtsim_healthy(const JtSim *s)
{
    const uint8_t *t = s->flash + 0x18000 - 16;
    uint32_t len = t[0] | t[1] << 8 | t[2] << 16, sum = t[4] | t[5] << 8 | t[6] << 16 | (uint32_t)t[7] << 24, got = 0;
    if (memcmp(t + 8, "\xac\xef\xac\xef", 4) || t[3] || len < 0x10000 || len > 0x18000) return 0;
    for (uint32_t i = 0; i <= len && i < 0x18000; i++) got += s->flash[i];
    return got == sum;
}

static int freeze(JtSim *s, const char *why) { s->frozen = 1; printf("  (pretend JT froze: %s)\n", why); return 0; }

int jtsim_packet(JtSim *s, const uint8_t *m, int n, uint8_t *r)
{
    if (s->frozen || s->started || s->silent) return 0;
    r[0] = 0x79;
    switch (s->state) {
    case IDLE:
        if (n == 1 && m[0] == 0x7f) return 1;
        if (n != 2) return freeze(s, "a command that wasn't one packet");
        if ((m[0] ^ m[1]) != 0xff) { r[0] = 0x1f; return 1; }
        switch (m[0]) {
        case 0x02: r[1] = 1; r[2] = 4; r[3] = s->chip ? (uint8_t)s->chip : 0x21; r[4] = 0x79; return 5;
        case 0xaa: { const char *i = s->info ? s->info : "BE_P0EJW_BOOT9"; int l = (int)strlen(i); r[1] = (uint8_t)l; memcpy(r + 2, i, (size_t)l); r[2 + l] = 0x79; return 3 + l; }
        case 0x44: if (s->nack_erase) { r[0] = 0x1f; return 1; } s->state = ERASE; return 1;
        case 0x31: s->state = ADDR; return 1;
        case 0x21: if (s->nack_go) { r[0] = 0x1f; return 1; } s->started = 1; return 1;
        }
        r[0] = 0x1f; return 1;
    case ERASE:
        s->state = IDLE;
        if (n != 3 || memcmp(m, "\xff\xff\x00", 3)) return freeze(s, "bad erase");
        memset(s->flash, 0xff, sizeof(s->flash)); s->erases++;
        return 1;
    case ADDR:
        if (n != 5) return freeze(s, "an address that wasn't one packet");
        s->addr = (uint32_t)m[0] << 24 | (uint32_t)m[1] << 16 | (uint32_t)m[2] << 8 | m[3];
        if ((m[0] ^ m[1] ^ m[2] ^ m[3]) != m[4] || s->addr < 0x08008000 || s->addr >= 0x08020000) { r[0] = 0x1f; s->state = IDLE; return 1; }
        s->state = DATA; return 1;
    }
    /* DATA */
    s->state = IDLE;
    int len = m[0] + 1, x = 0;
    if (n != len + 2 || n > 64 || len % 8) return freeze(s, "data that wasn't one packet");
    for (int i = 0; i < n; i++) x ^= m[i];
    uint32_t at = s->addr - 0x08008000;
    if (s->freeze_at && (int)at >= s->freeze_at) return freeze(s, "asked to by the test");
    if (x || (s->nack_at && (int)at >= s->nack_at)) { r[0] = 0x1f; return 1; }
    uint8_t p[256];
    fw_decrypt(m + 1, p, len, s->cbc);
    for (int i = 0; i < len; i++) { if (s->flash[at + i] != 0xff) return freeze(s, "written where it wasn't erased"); s->flash[at + i] = p[i]; }
    s->writes++;
    return 1;
}

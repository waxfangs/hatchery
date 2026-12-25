/* a pretend JT-4000 Micro that Linux itself finds on its USB port, through the kernel's own USB-over-a-socket (vhci).
 * So the real drivers, the real /sys and the real waiting are between it and the app.
 * Needs root and vhci-hcd. ./usbjt start.bin: begins as a synth running that firmware (or in update mode, with UPDATE_MODE set). On Ctrl-C it leaves. */
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "../fw.h"
#include "../log.h"
#include "jtsim.h"

#define VHCI "/sys/devices/platform/vhci_hcd.0/"
static JtSim jt;
static int s = -1, midi = 1;
static struct { uint32_t seq, len; } wait_in[64]; static int waits;
static uint8_t out[1024]; static int out_n;
static const uint8_t ID[2][18] = { { 18,1,0,2,2,0,0,64,0x97,0x13,0x7e,0x12,0,2,1,2,3,1 }, { 18,1,0,2,0,0,0,64,0x97,0x13,0x7d,0x12,0,2,1,2,3,1 } };
static const uint8_t SERIAL[67] = { 9,2,67,0,2,1,0,0xc0,50, 9,4,0,0,1,2,2,1,0, 5,0x24,0,0x10,1, 5,0x24,1,0,1, 4,0x24,2,2, 5,0x24,6,0,1,
    7,5,0x82,3,8,0,16, 9,4,1,0,2,10,0,0,0, 7,5,0x01,2,64,0,0, 7,5,0x81,2,64,0,0 };
static const uint8_t MIDI[101] = { 9,2,101,0,2,1,0,0x80,0xfa, 9,4,0,0,0,1,1,0,0, 9,0x24,1,0,1,9,0,1,1, 9,4,1,0,2,1,3,0,0, 7,0x24,1,0,1,0x41,0,
    6,0x24,2,1,1,0, 6,0x24,2,2,2,0, 9,0x24,3,1,3,1,2,1,0, 9,0x24,3,2,4,1,1,1,0, 9,5,0x01,2,64,0,0,0,0, 5,0x25,1,1,1, 9,5,0x81,2,64,0,0,0,0, 5,0x25,1,1,3 };

static int all(uint8_t *b, int n) { int g = 0; while (g < n) { ssize_t r = read(s, b + g, (size_t)(n - g)); if (r <= 0) return 0; g += (int)r; } return 1; }
static void p32(uint8_t *b, uint32_t v) { v = htonl(v); memcpy(b, &v, 4); }
static uint32_t g32(const uint8_t *b) { uint32_t v; memcpy(&v, b, 4); return ntohl(v); }
static void answer(uint32_t kind, uint32_t seq, int status, uint32_t actual, const uint8_t *d, int n)
{
    uint8_t h[48 + 1024]; memset(h, 0, 48);
    p32(h, kind); p32(h + 4, seq); p32(h + 20, (uint32_t)status); p32(h + 24, actual);
    if (n) memcpy(h + 48, d, (size_t)n);
    if (write(s, h, (size_t)(48 + n)) != 48 + n) printf("usbjt: socket: %s\n", strerror(errno));
}

static void plug(int m)
{
    int v[2]; char b[64];
    if (s >= 0) { shutdown(s, SHUT_RDWR); close(s); nap(.7); }
    midi = m; waits = out_n = 0;
    if (!m) jtsim_power(&jt);
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, v)) { perror("socketpair"); exit(1); }
    int f = open(VHCI "attach", O_WRONLY);
    int l = snprintf(b, sizeof(b), "0 %d 65538 2", v[1]);           /* port 0, full speed */
    for (int i = 0; i < 20; i++) { if (f >= 0 && write(f, b, (size_t)l) == l) { l = 0; break; } nap(.2); }
    if (l) { printf("usbjt: can't plug in: %s\n", strerror(errno)); exit(1); }
    close(f); close(v[1]); s = v[0];
    printf("usbjt: plugged in as %s\n", m ? "a synth" : "update mode"); fflush(stdout);
}

static void deliver(void)       /* a reply goes to whoever has been waiting longest */
{
    if (!out_n || !waits) return;
    answer(3, wait_in[0].seq, 0, (uint32_t)out_n, out, out_n);
    memmove(wait_in, wait_in + 1, sizeof(wait_in[0]) * (size_t)--waits); out_n = 0;
}

static void control(uint32_t seq, uint32_t len, const uint8_t *q)
{
    static uint8_t str[64]; const uint8_t *d = NULL; int n = 0;
    if (q[0] == 0x80 && q[1] == 6) {
        if (q[3] == 1) { d = ID[midi]; n = 18; }
        else if (q[3] == 2) { d = midi ? MIDI : SERIAL; n = d[2]; }
        else if (q[3] == 3) {
            const char *t = q[2] == 1 ? "BEHRINGER" : q[2] == 2 ? (midi ? "JT-4000 SDK" : "JT-4000 MICRO BOOTLOADER") : "207F3591";
            if (!q[2]) { memcpy(str, "\x04\x03\x09\x04", 4); n = 4; } else { for (n = 2; t[n / 2 - 1]; n += 2) { str[n] = (uint8_t)t[n / 2 - 1]; str[n + 1] = 0; } str[0] = (uint8_t)n; str[1] = 3; }
            d = str;
        } else { answer(3, seq, -EPIPE, 0, NULL, 0); return; }
    } else if (q[0] & 0x80) { answer(3, seq, -EPIPE, 0, NULL, 0); return; }
    if (n > (int)len) n = (int)len;
    answer(3, seq, 0, (q[0] & 0x80) ? (uint32_t)n : len, d, n);
}

static volatile sig_atomic_t bye;
static void on_int(int x) { (void)x; bye = 1; }

int main(int c, char **v)
{
    static uint8_t img[FW_SIZE]; uint8_t h[48], b[4096];
    uint32_t cb[2] = { FW_IV[0], FW_IV[1] };
    FILE *f = c > 1 ? fopen(v[1], "rb") : NULL;
    if (!f || fread(img, 1, FW_SIZE, f) != FW_SIZE) return 2;
    fw_decrypt(img, jt.flash, FW_SIZE, cb);
    if (getenv("FREEZE_AT")) jt.freeze_at = atoi(getenv("FREEZE_AT"));
    struct sigaction a = { .sa_handler = on_int }; sigaction(SIGINT, &a, NULL); sigaction(SIGTERM, &a, NULL);
    plug(getenv("UPDATE_MODE") == NULL);
    while (!bye) {
        struct pollfd p = { .fd = s, .events = POLLIN };
        if (poll(&p, 1, 200) <= 0) continue;
        if (!all(h, 48)) { printf("usbjt: unplugged\n"); break; }
        uint32_t kind = g32(h), seq = g32(h + 4), in = g32(h + 12), ep = g32(h + 16), len = g32(h + 24);
        if (kind == 2) {                                   /* never mind that one */
            int st = 0; uint32_t which = g32(h + 20);
            for (int i = 0; i < waits; i++) if (wait_in[i].seq == which) { memmove(wait_in + i, wait_in + i + 1, sizeof(wait_in[0]) * (size_t)(--waits - i)); st = -ECONNRESET; break; }
            answer(4, seq, st, 0, NULL, 0); continue;
        }
        if (len > sizeof(b)) return 3;
        if (!in && len && !all(b, (int)len)) break;
        if (ep == 0) { control(seq, len, h + 40); continue; }
        if (in) { if (ep == 1 && waits < 64) { wait_in[waits].seq = seq; wait_in[waits++].len = len; deliver(); } continue; }   /* (ep 2, news about the line: there never is any) */
        answer(3, seq, 0, len, NULL, 0);
        if (midi) {
            static const uint8_t RESTART[12] = { 4,0xf0,0,0x20, 4,0x32,0,1, 7,0x38,2,0xf7 };
            if (len >= 12 && !memcmp(b, RESTART, 12)) { printf("usbjt: asked to restart\n"); nap(.3); plug(0); }
            else { printf("usbjt: midi, %u bytes:", len); for (uint32_t i = 0; i < len && i < 16; i++) printf(" %02x", b[i]); printf("\n"); }
            continue;
        }
        out_n += jtsim_packet(&jt, b, (int)len, out + out_n);
        deliver();
        if (jt.started) { printf("usbjt: started. erased %d, wrote %d pieces, healthy %d\n", jt.erases, jt.writes, jtsim_healthy(&jt)); nap(.2); plug(jtsim_healthy(&jt)); if (getenv("FREEZE_AT")) jt.freeze_at = 0; }
    }
    if (s >= 0) close(s);
    return 0;
}

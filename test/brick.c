/* HATCHERY on a pretend Brick Pro with a pretend JT: the real app, its real buttons and its real wire code.
 * ./brick firmware.bin shots     The Brick's system files live in /tmp/hatchery-brick (see root.h).
 * serial way: a real terminal device (pty). direct way: the kernel's USB calls are answered here (--wrap=ioctl). */
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <linux/input.h>
#include <linux/usbdevice_fs.h>
#include "../app.h"
#include "../fw.h"
#include "../get.h"
#include "../net.h"
#include "../gfx.h"
#include "../jt.h"
#include "../log.h"
#include "../root.h"
#include "jtsim.h"

static JtSim jt;
static enum { OFF, PLAYING, UPDATE, GHOST } mode;
static int devnum = 4, serial = 1, serial_locked, unplug_at, deaf, ghost, comes_back = 1, second;
static int master = -1, slave_keep = -1, midi_rd = -1, freak_rd = -1;
static uint8_t reply[600]; static int reply_n;
static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER;
static volatile int quit, awake_seen, awake_missing, grab_power, grab_pad, usb_claims, disconnects;
static int fails, checks;
#define OK(c) do { checks++; if (!(c)) { fails++; printf("!!! FAILED line %d: %s\n", __LINE__, #c); } } while (0)

static void sh(const char *f, ...) { char c[900]; va_list a; va_start(a, f); vsnprintf(c, sizeof(c), f, a); va_end(a); if (system(c)) printf("(sh: %s)\n", c); }
static void put(const char *p, const char *f, ...) { char q[300], c[200]; snprintf(q, sizeof(q), ROOT "%s", p); va_list a; va_start(a, f); vsnprintf(c, sizeof(c), f, a); va_end(a); FILE *h = fopen(q, "w"); assert(h); fputs(c, h); fclose(h); }

static void vanish(void)
{
    if (master >= 0) close(master);
    if (slave_keep >= 0) close(slave_keep);
    if (midi_rd >= 0) close(midi_rd);
    master = slave_keep = midi_rd = -1;
    sh("rm -rf " ROOT "/sys/bus/usb/devices/1-1* " ROOT "/dev/ttyACM0 " ROOT "/dev/snd/midiC1D0 " ROOT "/proc/asound/card1 " ROOT "/dev/bus/usb/001/*");
    reply_n = 0; mode = OFF;
}

static void usb_device(const char *name, const char *pid, int dev)
{
    char p[100];
    sh("mkdir -p " ROOT "/sys/bus/usb/devices/%s", name);
    snprintf(p, sizeof(p), "/sys/bus/usb/devices/%s/idVendor", name); put(p, "1397\n");
    snprintf(p, sizeof(p), "/sys/bus/usb/devices/%s/idProduct", name); put(p, "%s\n", pid);
    snprintf(p, sizeof(p), "/sys/bus/usb/devices/%s/busnum", name); put(p, "1\n");
    snprintf(p, sizeof(p), "/sys/bus/usb/devices/%s/devnum", name); put(p, "%d\n", dev);
}

static void appear_playing(void)
{
    sh("mkdir -p " ROOT "/proc/asound/card1 && mkfifo " ROOT "/dev/snd/midiC1D0");
    usb_device("1-1", "127d", ++devnum);
    midi_rd = open(ROOT "/dev/snd/midiC1D0", O_RDONLY | O_NONBLOCK);
    put("/proc/asound/card1/usbid", "1397:127d\n");
    mode = PLAYING;
}

static void appear_update(void)
{
    jtsim_power(&jt);
    ++devnum;
    if (serial) {
        master = open("/dev/ptmx", O_RDWR | O_NOCTTY | O_NONBLOCK);
        assert(master >= 0 && !grantpt(master) && !unlockpt(master));
        slave_keep = open(ptsname(master), O_RDWR | O_NOCTTY);
        /* a serial_locked port exists but can't be opened */
        if (serial_locked) sh("ln -s /nowhere/at/all " ROOT "/dev/ttyACM0"); else sh("ln -s %s " ROOT "/dev/ttyACM0", ptsname(master));
        sh("mkdir -p " ROOT "/sys/bus/usb/devices/1-1:1.0/tty/ttyACM0");
    } else sh("mkdir -p " ROOT "/sys/bus/usb/devices/1-1:1.0");
    /* what the Brick reads from the device itself: a serial port has a control part and a data part */
    static const uint8_t d[] = { 18,1,0,2,2,0,0,64,0x97,0x13,0x7e,0x12,0,2,1,2,3,1,
        9,2,67,0,2,1,0,0xc0,50, 9,4,0,0,1,2,2,1,0, 5,0x24,0,0x10,1, 5,0x24,1,0,1, 4,0x24,2,2, 5,0x24,6,0,1,
        7,5,0x82,3,8,0,16, 9,4,1,0,2,10,0,0,0, 7,5,0x01,2,64,0,0, 7,5,0x81,2,64,0,0 };
    char p[200]; snprintf(p, sizeof(p), ROOT "/dev/bus/usb/001/%03d", devnum);
    FILE *f = fopen(p, "w"); fwrite(d, 1, sizeof(d), f); fclose(f);
    if (second) usb_device("1-2", "127e", 99);
    usb_device("1-1", "127e", devnum);
    mode = UPDATE;
}

/* the switch on the JT. by_hand: with OSC + SETTINGS held */
static void switch_on(int by_hand) { pthread_mutex_lock(&mx); vanish(); if (by_hand || !jtsim_healthy(&jt)) appear_update(); else appear_playing(); pthread_mutex_unlock(&mx); }
static void switch_off(void) { pthread_mutex_lock(&mx); vanish(); pthread_mutex_unlock(&mx); }

static void hear(const uint8_t *m, int n)
{
    if (unplug_at && jt.writes * 32 >= unplug_at) { unplug_at = 0; vanish(); return; }
    if (access(ROOT "/tmp/stay_awake", F_OK)) awake_missing++; else awake_seen++;
    int k = jtsim_packet(&jt, m, n, reply + reply_n);
    if (serial && !serial_locked) { if (k && write(master, reply, (size_t)k) != k) printf("pty write\n"); } else reply_n += k;
}

/* the pretend JT lives here */
static void *life(void *u)
{
    (void)u;
    double go = 0;
    while (!quit) {
        pthread_mutex_lock(&mx);
        uint8_t b[600];
        if (mode == PLAYING) {
            ssize_t n = read(midi_rd, b, sizeof(b));
            if (n == 9 && !memcmp(b, "\xf0\x00\x20\x32\x00\x01\x38\x02\xf7", 9) && !deaf) { vanish(); pthread_mutex_unlock(&mx); nap(.3); pthread_mutex_lock(&mx); appear_update(); }
        } else if (mode == UPDATE) {
            if (serial && !serial_locked) { struct pollfd p = { .fd = master, .events = POLLIN }; if (poll(&p, 1, 0) > 0) { ssize_t n = read(master, b, sizeof(b)); if (n > 0) hear(b, (int)n); } }
            if (mode == UPDATE && jt.started) { if (ghost) mode = GHOST; else if (!go) go = now_s() + .1; else if (now_s() > go) { go = 0; vanish(); if (comes_back && jtsim_healthy(&jt)) appear_playing(); } }
        }
        pthread_mutex_unlock(&mx);
        nap(.00002);
    }
    return NULL;
}

/* the kernel, as far as the direct way and the power button need it */
int __real_ioctl(int fd, unsigned long req, ...);
int __wrap_ioctl(int fd, unsigned long req, ...)
{
    va_list a; va_start(a, req); void *p = va_arg(a, void *); va_end(a);
    char link[64], path[300]; snprintf(link, sizeof(link), "/proc/self/fd/%d", fd);
    ssize_t l = readlink(link, path, sizeof(path) - 1); path[l > 0 ? l : 0] = 0;
    if (strstr(path, "/dev/input/event")) {
        int power = strstr(path, "event1") != NULL;
        if (req == EVIOCGRAB) { if (power) grab_power = (int)(long)p; else grab_pad = (int)(long)p; return 0; }
        unsigned char *k = p; k[KEY_POWER / 8] |= 1 << (KEY_POWER % 8);
        if (!power) k[BTN_GAMEPAD / 8] |= 1 << (BTN_GAMEPAD % 8);
        return 64;
    }
    if (!strstr(path, "/dev/bus/usb/")) return __real_ioctl(fd, req, p);
    if (strstr(path, "deleted")) { errno = ENODEV; return -1; }
    if (req == USBDEVFS_IOCTL) { disconnects++; return 0; }
    if (req == USBDEVFS_CLAIMINTERFACE) { usb_claims++; return 0; }
    if (req == USBDEVFS_CONTROL) return ((struct usbdevfs_ctrltransfer *)p)->wLength;
    if (req != USBDEVFS_BULK) { errno = EINVAL; return -1; }
    struct usbdevfs_bulktransfer *t = p;
    double until = now_s() + t->timeout / 1000.;
    for (;;) {
        pthread_mutex_lock(&mx);
        if (mode != UPDATE && mode != GHOST) { pthread_mutex_unlock(&mx); errno = ENODEV; return -1; }
        if (!(t->ep & 0x80)) { hear(t->data, (int)t->len); int gone = mode == OFF; pthread_mutex_unlock(&mx); if (gone) { errno = ENODEV; return -1; } return (int)t->len; }
        if (reply_n) { int n = reply_n; assert(t->len % 64 == 0); memcpy(t->data, reply, (size_t)n); reply_n = 0; pthread_mutex_unlock(&mx); return n; }
        pthread_mutex_unlock(&mx);
        if (now_s() > until) { errno = ETIMEDOUT; return -1; }
        nap(.0001);
    }
}

/* the internet: a folder. tools/shelf.sh fills it, just as on GitHub */
static int net_off, net_slow, net_break;      /* net_break: this many files arrive, then one is damaged */
int net_get(const char *host, const char *path, unsigned char **out, long *n, long max, atomic_long *count, atomic_int *stop)
{
    char p[500];
    *out = NULL; *n = 0;
    if (strcmp(host, SHELF_HOST) || strncmp(path, SHELF_PATH, strlen(SHELF_PATH))) return N_SITE;
    for (int i = 0; i < net_slow; i++) { nap(.01); if (*stop) return N_STOPPED; }
    if (net_off == 1) return N_OFFLINE;
    snprintf(p, sizeof(p), ROOT "/web%s", path + strlen(SHELF_PATH));
    FILE *f = fopen(p, "rb");
    if (!f) return N_SITE;
    unsigned char *b = malloc((size_t)max + 1);
    *n = (long)fread(b, 1, (size_t)max, f); b[*n] = 0; fclose(f);
    if (strstr(path, "/files/") && net_break && !--net_break) b[*n / 2] ^= 4;
    if (count) *count += *n;
    *out = b;
    return N_OK;
}

/* ---------- pressing the app's buttons ---------- */
static const char *shots;
static void shot(const char *name)
{
    char p[300]; snprintf(p, sizeof(p), "%s/%s.ppm", shots, name);
    app_draw();
    FILE *f = fopen(p, "wb"); if (!f) return;
    fprintf(f, "P6 %d %d 255\n", SW, SH);
    for (int i = 0; i < SW * SH; i++) { uint8_t c[3] = { (uint8_t)(px[i] >> 16), (uint8_t)(px[i] >> 8), (uint8_t)px[i] }; fwrite(c, 1, 3, f); }
    fclose(f);
}
static void pass(double s) { for (double t = now_s() + s; now_s() < t; nap(.01)) app_tick(); }
static void go_to(const char *name)     /* from the list to a firmware's info */
{
    while (app_screen() != S_LIST) { app_press(B_B); pass(.45); }
    for (int i = 0; i < shelf_n; i++) { int here = 0; for (int k = 0; k < shelf_n; k++) if (!strcmp(shelf[k].name, name)) here = 1; if (!here) break; }
    /* top of the list first: the list goes round, so count */
    static int at; at = 0;
    app_start(ROOT "/firmwares");
    while (at < shelf_n && strcmp(shelf[at].name, name)) { app_press(B_DOWN); at++; }
    app_press(B_A); pass(.45);
}
static int finish(void) { double t = now_s(); while (jt_busy() && now_s() - t < 60) { app_tick(); app_draw(); nap(.01); } pass(.45); return jt_result(); }
static int send_it(void) { app_press(B_A); OK(app_screen() == S_SEND); return finish(); }

static int get_it(void) { app_press(B_X); OK(app_screen() == S_GET); double t = now_s(); while (get_phase() != G_DONE && now_s() - t < 30) { app_tick(); app_draw(); nap(.005); } pass(.45); return get_got()->result; }
static int is_there(const char *f) { char p[400]; snprintf(p, sizeof(p), ROOT "/firmwares/%s", f); return !access(p, F_OK); }
static const char *CWD_NEW = "hatchery.new";

static void over_wifi(const char *fw)
{
    printf("\n===== NEW ONES OVER WI-FI =====\n");
    #define SHELF(v) sh("sh tools/shelf.sh " ROOT "/online " ROOT "/online-app " v " " ROOT "/web")
    #define HOME() do { while (app_screen() != S_LIST) { app_press(B_B); pass(.45); } } while (0)
    unlink(CWD_NEW);
    sh("cp -r " ROOT "/firmwares " ROOT "/keep; rm -rf " ROOT "/firmwares/*; mkdir -p " ROOT "/online; cp -r firmwares/UNDERGLOW firmwares/STOCK " ROOT "/online/; echo app one > " ROOT "/online-app");
    SHELF("1.0");
    app_start(ROOT "/firmwares"); OK(shelf_n == 0); shot("a-empty");
    OK(get_it() == G_OK); OK(get_got()->fresh == 2 && !get_got()->better && !get_got()->app); shot("b-got"); HOME();
    OK(shelf_n == 2); OK(is_there("UNDERGLOW/underglow.bin") && is_there("UNDERGLOW/about.txt") && is_there("UNDERGLOW/picture.png")); OK(!is_there(".incoming"));
    printf("\n## nothing new\n");
    OK(get_it() == G_OK); OK(!get_got()->fresh && !get_got()->better && !get_got()->app); shot("c-nothing"); HOME();
    printf("\n## one new, one changed, and the owner's own things are left alone\n");
    sh("cp '%s' " ROOT "/firmwares/STOCK/JT-stock.bin; mkdir " ROOT "/firmwares/MINE; echo Mine > " ROOT "/firmwares/MINE/about.txt; cp -r " ROOT "/online/UNDERGLOW " ROOT "/online/'MOTH 2'; echo 'Better words' > " ROOT "/online/UNDERGLOW/about.txt; echo app two > " ROOT "/online-app", fw);
    SHELF("9.10");
    OK(get_it() == G_OK); OK(get_got()->fresh == 1 && get_got()->better == 1 && get_got()->app); shot("d-got-app"); HOME();
    OK(is_there("MOTH 2/underglow.bin") && is_there("MINE/about.txt") && is_there("STOCK/JT-stock.bin")); OK(shelf_n == 4);
    int w = 0; for (int i = 0; i < shelf_n; i++) if (!strcmp(shelf[i].name, "Better words")) w = 1;
    OK(w); OK(!access(CWD_NEW, F_OK)); OK(!system("cmp -s hatchery.new " ROOT "/online-app"));
    OK(get_it() == G_OK); OK(!get_got()->fresh && !get_got()->better && get_got()->app); shot("e-app-only"); HOME();    /* still waiting to be opened: not fetched again */
    unlink(CWD_NEW);
    printf("\n## no Wi-Fi, no site, damaged on the way, stopped\n");
    sh("cp -r " ROOT "/online/UNDERGLOW " ROOT "/online/WISP"); SHELF("1.0");
    net_off = 1; OK(get_it() == G_OFFLINE); shot("f-offline"); HOME(); net_off = 0;
    sh("mv " ROOT "/web " ROOT "/web2"); OK(get_it() == G_SITE); HOME(); sh("mv " ROOT "/web2 " ROOT "/web");
    for (int k = 1; k <= 3; k++) { net_break = k; OK(get_it() == G_DAMAGED); HOME(); OK(!is_there("WISP") && !is_there(".incoming")); }
    net_slow = 30; app_press(B_X); pass(.45); shot("g-bringing"); app_press(B_B); OK(app_screen() == S_LIST); pass(.8); OK(!is_there("WISP") && !is_there(".incoming")); net_slow = 0;
    printf("\n## an index that's up to no good\n");
    sh("cp " ROOT "/web/index.txt " ROOT "/web/good; S=$(ls " ROOT "/web/files | head -1); Z=$(stat -c %%s " ROOT "/web/files/$S); for w in ../evil.txt /tmp/evil.txt .x/evil.txt A/../../evil.txt A/B/evil.txt A/run.sh 'A/x;y.txt' A/.txt; do echo \"file $Z $S $w\"; done >> " ROOT "/web/index.txt; echo 'file 98304 0000 A/a.bin' >> " ROOT "/web/index.txt");
    OK(get_it() == G_OK); OK(get_got()->fresh == 1); HOME(); OK(is_there("WISP/underglow.bin") && !is_there("A") && access(ROOT "/evil.txt", F_OK) && access("/tmp/evil.txt", F_OK));
    sh("echo '<html>Please sign in to this Wi-Fi</html>' > " ROOT "/web/index.txt"); OK(get_it() == G_SITE); HOME();
    printf("\n## a firmware that's broken at the source, and Behringer's file by mistake\n");
    sh("mkdir " ROOT "/online/BROKEN; head -c 98304 /dev/urandom > " ROOT "/online/BROKEN/b.bin"); SHELF("1.0"); OK(get_it() == G_DAMAGED); HOME(); OK(!is_there("BROKEN")); sh("rm -r " ROOT "/online/BROKEN");
    sh("cp '%s' " ROOT "/online/STOCK/x.bin; sh tools/shelf.sh " ROOT "/online " ROOT "/online-app 1.0 " ROOT "/web 2>/dev/null && touch " ROOT "/oops", fw); OK(access(ROOT "/oops", F_OK));
    sh("rm -rf " ROOT "/firmwares; mv " ROOT "/keep " ROOT "/firmwares");
}

static uint8_t *plain_of(const uint8_t *img) { static uint8_t p[FW_SIZE]; uint32_t c[2] = { FW_IV[0], FW_IV[1] }; fw_decrypt(img, p, FW_SIZE, c); return p; }
static uint8_t img[FW_SIZE + 1];
static void well(void) { jt.info = NULL; jt.chip = jt.freeze_at = jt.nack_at = jt.nack_erase = jt.nack_go = jt.silent = 0; serial_locked = unplug_at = deaf = ghost = second = 0; comes_back = 1; jt.erases = jt.writes = 0; memcpy(jt.flash, plain_of(img), FW_SIZE); awake_seen = awake_missing = 0; }
static int loaded(void) { return !memcmp(jt.flash, plain_of(img), FW_SIZE); }

static void both_ways(void)
{
    printf("\n===== %s =====\n", serial ? "SERIAL PORT" : "DIRECT USB");
    int claims = usb_claims, r;

    printf("\n## from a running firmware, all the way\n");
    well(); memset(jt.flash + 100, 7, 50); jt.flash[100] ^= 0; memcpy(jt.flash, plain_of(img), FW_SIZE); switch_on(0);
    go_to("PRETEND"); if (serial) shot("2-info");
    app_press(B_A); OK(app_screen() == S_SEND);
    double t = now_s(); int shots_left = serial, b_pressed = 0;
    while (jt_busy() && now_s() - t < 60) {
        if (jt_phase() >= J_ERASE) { app_press(B_B); b_pressed++; OK(app_screen() == S_SEND); OK(grab_power == 1); OK(grab_pad == 0); }
        if (shots_left && jt_sent() > 60000) { shot("3-sending"); shots_left = 0; }
        app_tick(); nap(.005);
    }
    OK(b_pressed > 3); OK(jt_result() == R_OK_BACK); OK(jt_phase() == J_DONE);
    pass(.45); if (serial) shot("4-done");
    OK(jt.erases == 1); OK(jt.writes == 3072); OK(loaded());
    OK(awake_seen > 9000 && !awake_missing); OK(grab_power == 0); OK(access(ROOT "/tmp/stay_awake", F_OK) != 0);
    OK((usb_claims > claims) == !serial);
    app_press(B_A); OK(app_screen() == S_LIST);

    printf("\n## by hand, OSC + SETTINGS\n");
    well(); memset(jt.flash, 0, sizeof(jt.flash)); switch_on(1); go_to("PRETEND"); OK(send_it() == R_OK_BACK); OK(loaded());

    printf("\n## it isn't there, but a MicroFreak is\n");
    well(); switch_off(); go_to("PRETEND"); OK(send_it() == R_NOT_FOUND); if (serial) shot("5-not-found");
    { uint8_t b[16]; OK(read(freak_rd, b, 16) <= 0); }

    printf("\n## something else answers, or answers oddly: nothing may be erased\n");
    const char *infos[] = { "0722-ACI_BOOTA", "BE_P0EJW_BOO", "SOMETHING ELSE", "BE_P0ej_BOOT99" };
    for (int i = 0; i < 4; i++) { well(); jt.info = infos[i]; switch_on(1); go_to("PRETEND"); OK(send_it() == R_NOT_JT); OK(!jt.erases && !jt.writes && loaded()); }
    well(); jt.chip = 0x22; switch_on(1); go_to("PRETEND"); OK(send_it() == R_NOT_JT); OK(!jt.erases);
    well(); jt.silent = 1; switch_on(1); go_to("PRETEND"); OK(send_it() == R_NO_ANSWER); OK(!jt.erases);
    well(); second = 1; switch_on(1); go_to("PRETEND"); OK(send_it() == R_TWO); OK(!jt.erases); sh("rm -rf " ROOT "/sys/bus/usb/devices/1-2");

    printf("\n## asked for update mode, never gets there; and B while waiting\n");
    well(); deaf = 1; switch_on(0); go_to("PRETEND"); OK(send_it() == R_NO_UPDATE); OK(!jt.erases);
    go_to("PRETEND"); app_press(B_A); pass(.3); app_press(B_B); r = finish(); OK(r == R_CANCELLED); OK(app_screen() == S_INFO); OK(!jt.erases);

    printf("\n## it freezes partway. Again without switching off: refused. Switched off and on: works\n");
    well(); jt.freeze_at = 40000; switch_on(0); go_to("PRETEND"); OK(send_it() == R_STOPPED); if (serial) shot("6-stopped");
    OK(grab_power == 0); jt.freeze_at = 0; jt.frozen = 0; r = jt.writes;
    OK(send_it() == R_SWITCH_FIRST); OK(jt.writes == r);
    switch_off(); pass(.1); OK(send_it() == R_NOT_FOUND);
    switch_on(0); OK(mode == UPDATE); pass(.1); OK(send_it() == R_OK_BACK); OK(loaded());

    printf("\n## the cable comes out partway, then goes back in\n");
    well(); unplug_at = 50000; switch_on(0); go_to("PRETEND"); t = now_s(); OK(send_it() == R_STOPPED); OK(now_s() - t < 4); OK(!loaded());
    switch_on(0); OK(mode == UPDATE); pass(.1); OK(send_it() == R_OK_BACK); OK(loaded());

    printf("\n## it says no: to erasing, to a piece, to starting\n");
    well(); jt.nack_erase = 1; switch_on(0); go_to("PRETEND"); OK(send_it() == R_STOPPED);
    well(); jt.nack_at = 64; switch_on(0); go_to("PRETEND"); OK(send_it() == R_STOPPED);
    well(); jt.nack_go = 1; switch_on(0); go_to("PRETEND"); OK(send_it() == R_NO_START); OK(loaded());

    printf("\n## Behringer's own firmware leaves a ghost; other firmwares may have no USB\n");
    well(); ghost = 1; switch_on(0); go_to("PRETEND"); OK(send_it() == R_OK_SWITCH); OK(loaded()); if (serial) shot("7-done-switch");
    well(); comes_back = 0; switch_on(0); go_to("PRETEND"); OK(send_it() == R_OK_SWITCH); OK(loaded());
}

int main(int c, char **v)
{
    assert(c == 3);
    shots = v[2];
    setvbuf(stdout, NULL, _IOLBF, 0);
    FILE *f = fopen(v[1], "rb"); assert(f); assert(fread(img, 1, sizeof(img), f) == FW_SIZE); fclose(f);
    px = malloc(SW * SH * 4);
    sh("rm -rf " ROOT " && mkdir -p " ROOT "/tmp " ROOT "/dev/input " ROOT "/dev/snd " ROOT "/dev/bus/usb/001 " ROOT "/proc/asound/card0 " ROOT "/sys/bus/usb/devices/usb1 " ROOT "/sys/power " ROOT "/sys/class/power_supply/axp2202-battery " ROOT "/firmwares && touch " ROOT "/dev/input/event1 " ROOT "/dev/input/event3 " ROOT "/sys/power/wake_lock " ROOT "/sys/power/wake_unlock && mkfifo " ROOT "/dev/snd/midiC0D0");
    put("/proc/asound/card0/usbid", "1c75:0601\n");
    freak_rd = open(ROOT "/dev/snd/midiC0D0", O_RDONLY | O_NONBLOCK);
    put("/sys/class/power_supply/axp2202-battery/type", "Battery\n");
    put("/sys/class/power_supply/axp2202-battery/capacity", "81\n");
    put("/sys/class/power_supply/axp2202-battery/status", "Discharging\n");
    sh("cp -r firmwares/* " ROOT "/firmwares/; mkdir " ROOT "/firmwares/PRETEND; cp '%s' " ROOT "/firmwares/PRETEND/x.bin; cp firmwares/UNDERGLOW/*.png " ROOT "/firmwares/PRETEND/", v[1]);
    put("/firmwares/PRETEND/about.txt", "PRETEND\nOnly for testing.\n");
    well();
    pthread_t th; pthread_create(&th, NULL, life, NULL);

    printf("## which files are good\n");
    static uint8_t w[FW_SIZE + 1];
    #define TRY(why_not) do { const char *q = fw_check(w, FW_SIZE); printf("  %s: %s\n", #why_not, q ? q : "good"); OK(q != NULL); } while (0)
    OK(fw_check(img, FW_SIZE) == NULL); OK(fw_check(img, FW_SIZE - 1)); OK(fw_check(img, FW_SIZE + 1)); OK(fw_check(img, 0));
    memcpy(w, img, FW_SIZE); w[5000] ^= 1; TRY(one bit flipped);
    memcpy(w, plain_of(img), FW_SIZE); TRY(not encrypted);
    memset(w, 0, FW_SIZE); TRY(all zeros);
    memcpy(w, img, FW_SIZE); memset(w + 60000, 0xff, FW_SIZE - 60000); TRY(a copy that broke off);

    printf("\n## the list\n");
    app_start(ROOT "/firmwares"); shot("1-list");
    int n = shelf_n;
    sh("mkdir -p " ROOT "/firmwares/NEW-ONE && printf '\\357\\273\\277Moth\\r\\nA soft \\342\\200\\234flutter\\342\\200\\235 \\342\\200\\224 warm\\r\\n' > " ROOT "/firmwares/NEW-ONE/about.txt"); pass(2.3);
    OK(shelf_n == n + 1); for (int i = 0; i < shelf_n; i++) if (strstr(shelf[i].dir, "NEW-ONE")) { OK(!strcmp(shelf[i].name, "Moth")); OK(!strcmp(shelf[i].text[0], "A soft \"flutter\" - warm")); }
    go_to("Moth"); shot("8-no-file"); app_press(B_A); OK(app_screen() == S_INFO); OK(!jt_busy());
    sh("rm -rf " ROOT "/firmwares/NEW-ONE; head -c 70000 '%s' > " ROOT "/firmwares/PRETEND/x.bin", v[1]);
    go_to("PRETEND"); app_press(B_A); OK(app_screen() == S_INFO); OK(!jt_busy());
    sh("cp '%s' " ROOT "/firmwares/PRETEND/x.bin", v[1]);

    printf("\n## low battery\n");
    switch_on(1); put("/sys/class/power_supply/axp2202-battery/capacity", "14\n");
    go_to("PRETEND"); app_press(B_A); OK(app_screen() == S_INFO); OK(!jt_busy() && !jt.erases); shot("9-low");
    put("/sys/class/power_supply/axp2202-battery/capacity", "81\n");

    printf("\n## stay_awake was already there: leave it there\n");
    put("/tmp/stay_awake", "1\n"); go_to("PRETEND"); OK(send_it() == R_OK_BACK); OK(!access(ROOT "/tmp/stay_awake", F_OK)); sh("rm " ROOT "/tmp/stay_awake");

    over_wifi(v[1]);

    serial = 1; both_ways();
    serial = 0; both_ways();
    printf("\n## a serial port that won't open: over to direct USB\n");
    serial = 1; serial_locked = 0; well(); serial_locked = 1; switch_on(0); go_to("PRETEND"); OK(send_it() == R_OK_BACK); OK(loaded());

    while (app_screen() != S_LIST) { app_press(B_B); pass(.45); }
    pass(.7); app_press(B_B); OK(!app_open());
    quit = 1; pthread_join(th, NULL);
    printf("\n%d checks, %d failed\n", checks, fails);
    return fails != 0;
}

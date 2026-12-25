/* HATCHERY - everything said to the synth (see jt.h) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <termios.h>
#include <unistd.h>
#include <pthread.h>
#include <stdatomic.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <linux/usbdevice_fs.h>
#include "jt.h"
#include "fw.h"
#include "log.h"
#include "power.h"
#include "root.h"

#define USB ROOT "/sys/bus/usb/devices"
#define BASE 0x08008000u
#define CHUNK 32                   /* a message is then 34 bytes: always one USB packet, which the synth insists on */
#define ACK 0x79
#ifndef T_WAKE                     /* waiting times in seconds; the tests are less patient */
#define T_WAKE 15.0
#define T_TTY 3.0
#define T_REPLY 3.0
#define T_ERASE 20.0
#define T_BACK 8.0
#endif

static atomic_int phase, sent, result, running;
static atomic_int gate;            /* 0: can still be called off. 1: called off. 2: too late */

int jt_phase(void) { return phase; }
int jt_sent(void) { return sent; }
int jt_result(void) { return result; }
int jt_busy(void) { int p = phase; return p > J_IDLE && p < J_DONE; }
void jt_cancel(void) { int open = 0; atomic_compare_exchange_strong(&gate, &open, 1); }

/* ---------- finding it ---------- */
static int word(const char *path, char *out, size_t n)
{
    out[0] = 0;
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    if (!fgets(out, (int)n, f)) out[0] = 0;
    fclose(f);
    out[strcspn(out, "\r\n ")] = 0;
    return out[0] != 0;
}

typedef struct { char name[32]; int bus, dev; } Boot;    /* name: as in /sys, such as 1-1 */

/* the synth in update mode. Returns how many there are */
static int find_boot(Boot *b)
{
    DIR *d = opendir(USB);
    struct dirent *e;
    int n = 0;
    while (d && (e = readdir(d))) {
        char p[400], v[16];
        if (e->d_name[0] == '.' || strchr(e->d_name, ':') || strlen(e->d_name) > 30) continue;
        snprintf(p, sizeof(p), USB "/%.30s/idVendor", e->d_name);
        if (!word(p, v, sizeof(v)) || strcasecmp(v, "1397")) continue;
        snprintf(p, sizeof(p), USB "/%.30s/idProduct", e->d_name);
        if (!word(p, v, sizeof(v)) || strcasecmp(v, "127e")) continue;
        Boot t;
        memset(&t, 0, sizeof(t));
        snprintf(t.name, sizeof(t.name), "%.30s", e->d_name);
        snprintf(p, sizeof(p), USB "/%.30s/busnum", e->d_name);
        if (word(p, v, sizeof(v))) t.bus = atoi(v);
        snprintf(p, sizeof(p), USB "/%.30s/devnum", e->d_name);
        if (!word(p, v, sizeof(v))) continue;            /* it just left */
        t.dev = atoi(v);
        *b = t;
        n++;
    }
    if (d) closedir(d);
    return n;
}

/* the synth with a firmware running: a MIDI device with its own USB ID. Never picks another synth */
static int find_midi(char *out, size_t size)
{
    DIR *d = opendir(ROOT "/dev/snd");
    struct dirent *e;
    int n = 0;
    while (d && (e = readdir(d))) {
        int card, dev;
        char p[200], id[32];
        if (sscanf(e->d_name, "midiC%dD%d", &card, &dev) != 2) continue;
        snprintf(p, sizeof(p), ROOT "/proc/asound/card%d/usbid", card);
        if (!word(p, id, sizeof(id)) || strcasecmp(id, "1397:127d")) continue;
        if (out) snprintf(out, size, ROOT "/dev/snd/midiC%dD%d", card, dev);
        n++;
    }
    if (d) closedir(d);
    return n;
}

int jt_look(void)
{
    Boot b;
    return find_boot(&b) ? JT_WAITING : find_midi(NULL, 0) ? JT_PLAYING : JT_NONE;
}

/* what is on the USB port, for the log */
static void log_usb(void)
{
    DIR *d = opendir(USB);
    struct dirent *e;
    int n = 0;
    while (d && (e = readdir(d))) {
        char p[400], v[16], i[16], drv[300], *s;
        if (e->d_name[0] == '.' || !strncmp(e->d_name, "usb", 3) || strlen(e->d_name) > 40) continue;
        if (strchr(e->d_name, ':')) {
            snprintf(p, sizeof(p), USB "/%.40s/bInterfaceClass", e->d_name);
            word(p, v, sizeof(v));
            snprintf(p, sizeof(p), USB "/%.40s/driver", e->d_name);
            ssize_t r = readlink(p, drv, sizeof(drv) - 1);
            drv[r > 0 ? r : 0] = 0;
            s = strrchr(drv, '/');
            nlog("  usb %s: class %s, driver: %s", e->d_name, v, r > 0 ? (s ? s + 1 : drv) : "NONE");
        } else {
            snprintf(p, sizeof(p), USB "/%.40s/idVendor", e->d_name);
            word(p, v, sizeof(v));
            snprintf(p, sizeof(p), USB "/%.40s/idProduct", e->d_name);
            word(p, i, sizeof(i));
            nlog("  usb %s: %s:%s", e->d_name, v, i);
        }
        n++;
    }
    if (d) closedir(d);
    if (!n) nlog("  nothing on the USB port");
}

/* ---------- the wire: a serial port if the Brick makes one, straight USB if not ---------- */
typedef struct {
    int fd, direct;                /* direct: talking through usbfs */
    int ctrl_if, data_if, in, out; /* only for direct */
    uint8_t buf[512];
    int have, at;
} Link;

/* a device file, made by hand if the system knows the device but has no file for it */
static int open_node(const char *path, const char *sys_dev, int flags)
{
    int fd = open(path, flags);
    if (fd >= 0 || errno != ENOENT) return fd;
    char v[32];
    int ma, mi;
    if (!word(sys_dev, v, sizeof(v)) || sscanf(v, "%d:%d", &ma, &mi) != 2) { errno = ENOENT; return -1; }
    const char *tmp = ROOT "/tmp/hatchery-node";
    unlink(tmp);
    nlog("no %s, making one (%s)", path, v);
    if (mknod(tmp, S_IFCHR | 0600, makedev((unsigned)ma, (unsigned)mi))) return -1;
    fd = open(tmp, flags);
    int keep = errno;
    unlink(tmp);
    errno = keep;
    return fd;
}

/* its serial port's name, such as ttyACM0, from the synth's own corner of /sys */
static int tty_name(const Boot *b, char *out, size_t size, char *sysdir, size_t dsize)
{
    DIR *d = opendir(USB);
    struct dirent *e;
    int found = 0;
    size_t l = strlen(b->name);
    while (d && !found && (e = readdir(d))) {
        if (strncmp(e->d_name, b->name, l) || e->d_name[l] != ':' || strlen(e->d_name) > 60) continue;
        char p[300];
        snprintf(p, sizeof(p), USB "/%.60s/tty", e->d_name);
        DIR *t = opendir(p);
        struct dirent *f;
        while (t && !found && (f = readdir(t))) {
            if (strncmp(f->d_name, "tty", 3) || strlen(f->d_name) > 30) continue;
            snprintf(out, size, "%.30s", f->d_name);
            snprintf(sysdir, dsize, "%s/%.30s", p, f->d_name);
            found = 1;
        }
        if (t) closedir(t);
    }
    if (d) closedir(d);
    return found;
}

static int open_tty(Link *l, const Boot *b)
{
    char name[40], sys[400], path[500], dev[450];
    double until = now_s() + T_TTY;
    while (!tty_name(b, name, sizeof(name), sys, sizeof(sys))) {
        if (now_s() > until) { nlog("no serial port appeared for it"); return 0; }
        nap(.1);
    }
    snprintf(path, sizeof(path), ROOT "/dev/%s", name);
    snprintf(dev, sizeof(dev), "%s/dev", sys);
    int fd = -1;
    for (int i = 0; i < 10 && (fd = open_node(path, dev, O_RDWR | O_NOCTTY | O_NONBLOCK | O_CLOEXEC)) < 0; i++) nap(.1);
    if (fd < 0) { nlog("serial port %s won't open: %s", name, strerror(errno)); return 0; }
    struct termios t;
    if (tcgetattr(fd, &t)) { nlog("serial port %s: %s", name, strerror(errno)); close(fd); return 0; }
    cfmakeraw(&t);                 /* no echo, no translating: the bytes and nothing but the bytes */
    t.c_cflag |= CLOCAL | CREAD | CS8;
    t.c_cflag &= ~(tcflag_t)(PARENB | CSTOPB | CRTSCTS);
    t.c_cc[VMIN] = 0; t.c_cc[VTIME] = 0;
    cfsetispeed(&t, B115200); cfsetospeed(&t, B115200);
    if (tcsetattr(fd, TCSANOW, &t)) { nlog("serial port %s: %s", name, strerror(errno)); close(fd); return 0; }
    memset(l, 0, sizeof(*l));
    l->fd = fd;
    nlog("WAY IN: serial port %s", name);
    return 1;
}

static int control(int fd, int req, int value, int index, void *data, int n)
{
    struct usbdevfs_ctrltransfer c;
    memset(&c, 0, sizeof(c));
    c.bRequestType = 0x21; c.bRequest = (uint8_t)req; c.wValue = (uint16_t)value; c.wIndex = (uint16_t)index;
    c.wLength = (uint16_t)n; c.timeout = 1000; c.data = data;
    return ioctl(fd, USBDEVFS_CONTROL, &c);
}

static int open_usb(Link *l, const Boot *b)
{
    char path[200], dev[200];
    snprintf(path, sizeof(path), ROOT "/dev/bus/usb/%03d/%03d", b->bus, b->dev);
    snprintf(dev, sizeof(dev), USB "/%s/dev", b->name);
    int fd = open_node(path, dev, O_RDWR | O_CLOEXEC);
    if (fd < 0) { nlog("direct USB %s won't open: %s", path, strerror(errno)); return 0; }
    uint8_t d[1024];
    int n = (int)read(fd, d, sizeof(d)), cur = -1;
    memset(l, 0, sizeof(*l));
    l->fd = fd; l->direct = 1; l->ctrl_if = l->data_if = l->in = l->out = -1;
    for (int i = 0; i + 2 <= n && d[i] >= 2 && i + d[i] <= n; i += d[i]) {
        if (d[i + 1] == 4 && d[i] >= 9) {                              /* an interface */
            cur = d[i + 5] == 10 && l->data_if < 0 ? (l->data_if = d[i + 2]) : -1;
            if (d[i + 5] == 2 && l->ctrl_if < 0) l->ctrl_if = d[i + 2];
        } else if (d[i + 1] == 5 && d[i] >= 7 && cur >= 0 && (d[i + 3] & 3) == 2) {
            if (d[i + 2] & 0x80) l->in = d[i + 2]; else l->out = d[i + 2];
        }
    }
    if (l->data_if < 0 || l->in < 0 || l->out < 0) { nlog("direct USB: it doesn't look like a serial port inside (%d bytes read)", n); close(fd); return 0; }
    int ifs[2] = { l->ctrl_if, l->data_if };
    for (int i = 0; i < 2; i++) {
        if (ifs[i] < 0) continue;
        struct usbdevfs_ioctl off = { .ifno = ifs[i], .ioctl_code = USBDEVFS_DISCONNECT, .data = NULL };
        ioctl(fd, USBDEVFS_IOCTL, &off);                               /* no driver on it? Then this does nothing */
        unsigned u = (unsigned)ifs[i];
        if (ioctl(fd, USBDEVFS_CLAIMINTERFACE, &u) < 0) { nlog("direct USB: part %d is taken: %s", ifs[i], strerror(errno)); close(fd); return 0; }
    }
    uint8_t coding[7] = { 0x00, 0xc2, 0x01, 0x00, 0, 0, 8 };           /* 115200 8N1 */
    int w = l->ctrl_if >= 0 ? l->ctrl_if : 0;
    int a = control(fd, 0x20, 0, w, coding, 7), c = control(fd, 0x22, 3, w, NULL, 0);
    nlog("WAY IN: direct USB (in %02x, out %02x, line set %s, ready signal %s)", l->in, l->out, a < 0 ? "no" : "yes", c < 0 ? "no" : "yes");
    return 1;
}

static void link_close(Link *l) { if (l->fd >= 0) { if (!l->direct) tcflush(l->fd, TCIOFLUSH); close(l->fd); } l->fd = -1; }

static int link_write(Link *l, const uint8_t *b, int n)
{
    if (l->direct) {
        struct usbdevfs_bulktransfer t = { .ep = (unsigned)l->out, .len = (unsigned)n, .timeout = (unsigned)(T_REPLY * 1000), .data = (void *)b };
        return ioctl(l->fd, USBDEVFS_BULK, &t) == n;
    }
    /* all in one go or not at all: a message cut in two would freeze the synth */
    return write(l->fd, b, (size_t)n) == n;
}

/* exactly n bytes, or how many came before time ran out. -1: it's gone */
static int link_read(Link *l, uint8_t *b, int n, double wait)
{
    double until = now_s() + wait;
    int got = 0;
    while (got < n) {
        if (l->at < l->have) { b[got++] = l->buf[l->at++]; continue; }
        double left = until - now_s();
        if (left <= 0) return got;
        int r;
        l->at = l->have = 0;
        if (l->direct) {
            struct usbdevfs_bulktransfer t = { .ep = (unsigned)l->in, .len = sizeof(l->buf), .timeout = (unsigned)(left * 1000) + 1, .data = l->buf };
            r = ioctl(l->fd, USBDEVFS_BULK, &t);
            if (r < 0 && (errno == ETIMEDOUT || errno == EINTR)) continue;
        } else {
            struct pollfd p = { .fd = l->fd, .events = POLLIN };
            r = poll(&p, 1, (int)(left * 1000) + 1);
            if (r == 0 || (r < 0 && errno == EINTR)) continue;
            r = (int)read(l->fd, l->buf, sizeof(l->buf));
            if (r < 0 && (errno == EAGAIN || errno == EINTR)) { nap(.001); continue; }
            if (r == 0) r = -1;                                        /* poll said there's news, and the news is it left */
        }
        if (r < 0) return -1;
        l->have = r;
    }
    return got;
}

/* ---------- what is said ---------- */
static char why[160];
static int ack(Link *l, const char *what, double wait)
{
    uint8_t b = 0;
    int r = link_read(l, &b, 1, wait);
    if (r == 1 && b == ACK) return 1;
    if (r == 1) snprintf(why, sizeof(why), "%s: it said %02x, not yes", what, b);
    else snprintf(why, sizeof(why), "%s: %s", what, r < 0 ? "it left the USB port" : "no answer");
    return 0;
}
static int say(Link *l, const uint8_t *b, int n, const char *what, double wait)
{
    if (!link_write(l, b, n)) { snprintf(why, sizeof(why), "%s: could not send (%s)", what, strerror(errno)); return 0; }
    return ack(l, what, wait);
}
static int command(Link *l, uint8_t c, const char *what) { uint8_t b[2] = { c, (uint8_t)~c }; return say(l, b, 2, what, T_REPLY); }

static int get_id(Link *l, uint8_t id[3])
{
    if (!command(l, 0x02, "chip ID")) return 0;
    if (link_read(l, id, 3, T_REPLY) != 3) { snprintf(why, sizeof(why), "chip ID: cut short"); return 0; }
    return ack(l, "chip ID end", T_REPLY);
}

/* BE_P0xxx_BOOT...: the JT-4000 Micro. (The JT-4000M says 0722-...) */
static int is_micro(const uint8_t *s, int n)
{
    if (n < 13 || memcmp(s, "BE_P0", 5) || memcmp(s + 8, "_BOOT", 5)) return 0;
    for (int i = 5; i < 8; i++) if (!((s[i] >= '0' && s[i] <= '9') || (s[i] >= 'A' && s[i] <= 'Z'))) return 0;
    return 1;
}

/* R_OK_BACK if this really is the synth, waiting for a firmware. Changes nothing on it */
static int identify(Link *l)
{
    uint8_t hello = 0x7f, id[3], n = 0, info[256];
    if (l->direct) { while (link_read(l, info, 64, .05) > 0) { } } else tcflush(l->fd, TCIFLUSH);
    l->at = l->have = 0;
    if (!say(l, &hello, 1, "hello", T_REPLY) || !get_id(l, id) || !command(l, 0xaa, "info")) { nlog("%s", why); return R_NO_ANSWER; }
    if (link_read(l, &n, 1, T_REPLY) != 1 || link_read(l, info, n, T_REPLY) != n || !ack(l, "info end", T_REPLY)) { nlog("info: cut short"); return R_NO_ANSWER; }
    char s[80];
    int k = 0;
    for (; k < n && k < 79; k++) s[k] = info[k] >= 32 && info[k] < 127 ? (char)info[k] : '?';
    s[k] = 0;
    nlog("it says: chip %02x %02x %02x, \"%s\"", id[0], id[1], id[2], s);
    if (memcmp(id, "\x01\x04\x21", 3) || !is_micro(info, n)) return R_NOT_JT;
    return R_OK_BACK;
}

static int erase(Link *l)
{
    static const uint8_t all[3] = { 0xff, 0xff, 0x00 };
    return command(l, 0x44, "erase") && say(l, all, 3, "erasing", T_ERASE);
}

static int write_chunk(Link *l, uint32_t addr, const uint8_t *d)
{
    uint8_t a[5] = { (uint8_t)(addr >> 24), (uint8_t)(addr >> 16), (uint8_t)(addr >> 8), (uint8_t)addr, 0 }, m[CHUNK + 2];
    a[4] = a[0] ^ a[1] ^ a[2] ^ a[3];
    m[0] = CHUNK - 1;
    memcpy(m + 1, d, CHUNK);
    uint8_t x = m[0];
    for (int i = 0; i < CHUNK; i++) x ^= d[i];
    m[CHUNK + 1] = x;
    return command(l, 0x31, "write") && say(l, a, 5, "address", T_REPLY) && say(l, m, CHUNK + 2, "data", T_REPLY);
}

/* ---------- one visit to update mode is good for one firmware ----------
 * The synth's decoding starts fresh only when it's switched on. So once anything was erased or written, this
 * visit is used up, and the next try has to wait for a new one. Kept in /tmp in case the app is closed. */
#define USED ROOT "/tmp/hatchery-used"
static int is_used(const Boot *b)
{
    char v[32], me[32];
    snprintf(me, sizeof(me), "%d:%d", b->bus, b->dev);
    return word(USED, v, sizeof(v)) && !strcmp(v, me);
}
static void mark_used(const Boot *b)
{
    FILE *f = fopen(USED, "w");
    if (f) { fprintf(f, "%d:%d\n", b->bus, b->dev); fclose(f); }
}

static int called_off(void) { return gate == 1; }

static int visit(const uint8_t *img, Link *l)
{
    Boot b;
    char midi[200];
    nlog("--- sending. On the USB port:");
    log_usb();
    int n = find_boot(&b);
    if (n > 1) return R_TWO;
    if (n == 1 && is_used(&b)) { nlog("still in the update mode that was already used"); return R_SWITCH_FIRST; }
    if (!n) {
        int m = find_midi(midi, sizeof(midi));
        if (m > 1) return R_TWO;
        if (!m) { nlog("no JT-4000 Micro here"); return R_NOT_FOUND; }
        phase = J_WAKE;
        static const uint8_t restart[9] = { 0xf0, 0x00, 0x20, 0x32, 0x00, 0x01, 0x38, 0x02, 0xf7 };
        int fd = open(midi, O_WRONLY | O_NONBLOCK | O_CLOEXEC);
        ssize_t w = fd >= 0 ? write(fd, restart, sizeof(restart)) : -1;
        nlog("asked for update mode through %s: %s", midi, w == sizeof(restart) ? "sent" : strerror(errno));
        double until = now_s() + T_WAKE;
        while (!(n = find_boot(&b)) && now_s() < until && !called_off()) nap(.1);
        if (fd >= 0) close(fd);
        if (called_off()) return R_CANCELLED;
        if (!n) { nlog("it never got to update mode. On the USB port now:"); log_usb(); return R_NO_UPDATE; }
        if (n > 1) return R_TWO;
        nap(.5);
        nlog("it's in update mode:");
        log_usb();
    }
    phase = J_CHECK;
    if (!open_tty(l, &b) && !open_usb(l, &b)) return R_NO_WAY_IN;
    int r = identify(l);
    if (r != R_OK_BACK) return r;
    int open = 0;
    if (!atomic_compare_exchange_strong(&gate, &open, 2)) return R_CANCELLED;

    phase = J_ERASE;               /* from here on there's no turning back */
    mark_used(&b);
    double t = now_s();
    if (!erase(l)) { nlog("STOPPED while erasing. %s", why); return R_STOPPED; }
    nlog("erased in %.1f s", now_s() - t);
    phase = J_WRITE;
    t = now_s();
    for (int at = 0; at < FW_SIZE; at += CHUNK) {
        if (!write_chunk(l, BASE + (uint32_t)at, img + at)) { nlog("STOPPED at %d of %d bytes. %s", at, FW_SIZE, why); return R_STOPPED; }
        sent = at + CHUNK;
    }
    nlog("wrote %d bytes in %.1f s", FW_SIZE, now_s() - t);

    phase = J_START;
    static const uint8_t go[2] = { 0x21, 0xde };
    uint8_t a = ACK;
    if (link_write(l, go, 2) && link_read(l, &a, 1, 1.0) == 1 && a != ACK) { nlog("it would not start: %02x", a); return R_NO_START; }
    int bus = b.bus, dev = b.dev;
    for (double until = now_s() + T_BACK; find_boot(&b) && b.bus == bus && b.dev == dev; nap(.1)) {
        if (now_s() < until) continue;
        /* Behringer's own firmware, started this way, leaves its update mode's ghost on the port. A real one answers */
        uint8_t id[3];
        if (get_id(l, id)) { nlog("it's still in update mode"); return R_NO_START; }
        nlog("started, but still listed as update mode: needs switching off and on");
        return R_OK_SWITCH;
    }
    for (double until = now_s() + T_BACK; now_s() < until; nap(.1))
        if (find_midi(NULL, 0)) { nlog("DONE: it's back as a synth"); return R_OK_BACK; }
    nlog("it started, but no USB MIDI yet");
    return R_OK_SWITCH;
}

static void *work(void *p)
{
    uint8_t *img = p;
    Link l;
    memset(&l, 0, sizeof(l));
    l.fd = -1;
    power_hold();
    int r = visit(img, &l);
    power_release();
    nlog("ended: %d", r);
    result = r;
    phase = r <= R_OK_SWITCH ? J_DONE : J_FAIL;      /* the screen can go on: closing a frozen port may take a while */
    link_close(&l);
    free(img);
    running = 0;
    return NULL;
}

int jt_send(const uint8_t *img)
{
    int no = 0;
    if (!atomic_compare_exchange_strong(&running, &no, 1)) return 0;
    uint8_t *c = malloc(FW_SIZE);
    if (!c) { running = 0; return 0; }
    memcpy(c, img, FW_SIZE);
    sent = 0; gate = 0; result = -1; phase = J_LOOK;
    pthread_t t;
    if (pthread_create(&t, NULL, work, c)) { free(c); running = 0; phase = J_IDLE; return 0; }
    pthread_detach(t);
    return 1;
}

/* HATCHERY - new firmwares over Wi-Fi (see get.h) */
#include <dirent.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include "fw.h"
#include "get.h"
#include "log.h"
#include "net.h"
#include "sha.h"
#include "version.h"

#define MAXF 600
#define BIGGEST (8L * 1024 * 1024)
typedef struct { char dir[64], name[64], sha[65]; long size; int need; } File;
static File files[MAXF];
static int nfiles;
static atomic_int phase, running, stop;
static atomic_long came;
static long total;
static Got got;
static char root[200], base[200];

int get_phase(void) { return phase; }
int get_percent(void) { long c = came; return total > 0 ? (int)(c >= total ? 100 : c * 100 / total) : 0; }
void get_stop(void) { stop = 1; }
const Got *get_got(void) { return &got; }

/* only plain names: nothing from outside gets to choose another place on the card */
static int plain(const char *s)
{
    if (!*s || *s == '.' || *s == ' ') return 0;
    for (; *s; s++) if (!((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9') || strchr(" ._-", *s))) return 0;
    return s[-1] != '.' && s[-1] != ' ';
}
static int ends(const char *s, const char *e) { size_t a = strlen(s), b = strlen(e); return a > b && !strcasecmp(s + a - b, e); }

static int same(const char *path, long size, const char *sha)
{
    struct stat st;
    char h[65] = "";
    if (stat(path, &st) || st.st_size != size) return 0;
    FILE *f = fopen(path, "rb");
    unsigned char *b = f ? malloc((size_t)size + 1) : NULL;
    if (b && (long)fread(b, 1, (size_t)size, f) == size) sha_hex(b, (unsigned long)size, h);
    free(b);
    if (f) fclose(f);
    return !strcmp(h, sha);
}

static int save(const char *path, const unsigned char *b, long n)
{
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    int ok = (long)fwrite(b, 1, (size_t)n, f) == n && !fflush(f) && !fsync(fileno(f));
    if (fclose(f)) ok = 0;
    return ok;
}

static int newer(const char *a, const char *b)     /* 1.10 is newer than 1.9 */
{
    int x = 0, y = 0, p = 0, q = 0;
    sscanf(a, "%d.%d", &x, &y); sscanf(b, "%d.%d", &p, &q);
    return x > p || (x == p && y > q);
}

/* one file, checked against its fingerprint, into place under a temporary name */
static int fetch(const char *sha, long size, const char *to, int is_fw)
{
    char p[400], h[65];
    unsigned char *b; long n;
    snprintf(p, sizeof(p), "%s/files/%s", base, sha);
    int r = net_get(SHELF_HOST, p, &b, &n, BIGGEST, &came, &stop);
    if (r != N_OK) return r == N_OFFLINE ? G_OFFLINE : r == N_STOPPED ? G_STOPPED : G_SITE;
    sha_hex(b, (unsigned long)n, h);
    const char *w = n != size || strcmp(h, sha) ? "its fingerprint is wrong" : is_fw ? fw_check(b, n) : NULL;
    if (w) { nlog("%s: %s", to, w); free(b); return G_DAMAGED; }
    r = save(to, b, n) ? G_OK : G_CARD;
    if (r) nlog("couldn't write %s", to);
    free(b);
    return r;
}

static void sweep(const char *dir)      /* what an earlier try left behind */
{
    char p[700];
    DIR *d = opendir(dir);
    struct dirent *e;
    while (d && (e = readdir(d))) if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) { snprintf(p, sizeof(p), "%.400s/%.250s", dir, e->d_name); unlink(p); }
    if (d) closedir(d);
    rmdir(dir);
}

static int visit(void)
{
    unsigned char *b; long n;
    char p[500], q[500], app_sha[65] = "", app_v[16] = "";
    long app_size = 0;
    snprintf(p, sizeof(p), "%s/index.txt", base);
    int r = net_get(SHELF_HOST, p, &b, &n, 256 * 1024, NULL, &stop);
    if (r != N_OK) return r == N_OFFLINE ? G_OFFLINE : r == N_STOPPED ? G_STOPPED : G_SITE;
    nfiles = 0;
    char *save_ = NULL;
    char *line = strtok_r((char *)b, "\r\n", &save_);
    if (!line || strcmp(line, "HATCHERY 1")) { nlog("that isn't a shelf"); free(b); return G_SITE; }
    while ((line = strtok_r(NULL, "\r\n", &save_))) {
        File f; char where[140];
        memset(&f, 0, sizeof(f));
        if (sscanf(line, "app %15s %ld %64[0-9a-f]", app_v, &app_size, app_sha) == 3) continue;
        if (sscanf(line, "file %ld %64[0-9a-f] %139[^\n]", &f.size, f.sha, where) != 3 || nfiles == MAXF) continue;
        char *s = strchr(where, '/');
        if (!s || strlen(f.sha) != 64 || f.size <= 0 || f.size > BIGGEST) { nlog("skipped: %s", line); continue; }
        *s++ = 0;
        if (!plain(where) || !plain(s) || strlen(where) > 63 || strlen(s) > 63 || !(ends(s, ".bin") || ends(s, ".png") || ends(s, ".jpg") || ends(s, ".txt"))) { nlog("skipped: %s", line); continue; }
        snprintf(f.dir, sizeof(f.dir), "%.63s", where); snprintf(f.name, sizeof(f.name), "%.63s", s);
        files[nfiles++] = f;
    }
    free(b);
    nlog("the shelf: %d files, app %s", nfiles, app_v);

    /* what's missing here, or different? */
    total = 0;
    for (int i = 0; i < nfiles; i++) {
        snprintf(p, sizeof(p), "%s/%.63s/%.63s", root, files[i].dir, files[i].name);
        files[i].need = !same(p, files[i].size, files[i].sha);
        if (files[i].need) total += files[i].size;
    }
    int app = app_sha[0] && strlen(app_sha) == 64 && app_size > 0 && app_size <= BIGGEST && newer(app_v, VERSION);
    if (app && same("hatchery.new", app_size, app_sha)) { got.app = 1; snprintf(got.version, sizeof(got.version), "%s", app_v); app = 0; }
    if (app) total += app_size;
    phase = G_FETCHING;

    /* a folder at a time: everything arrives and is checked before anything on the shelf changes */
    for (int i = 0; i < nfiles; i++) {
        if (!files[i].need) continue;
        char in[300], to[300];
        const char *dir = files[i].dir;
        struct stat st;
        snprintf(in, sizeof(in), "%s/.incoming", root); snprintf(to, sizeof(to), "%s/%.63s", root, dir);
        sweep(in);
        if (mkdir(in, 0755)) { nlog("couldn't make %s", in); return G_CARD; }
        for (int k = i; k < nfiles; k++) {
            if (!files[k].need || strcmp(files[k].dir, dir)) continue;
            snprintf(p, sizeof(p), "%s/%s", in, files[k].name);
            r = fetch(files[k].sha, files[k].size, p, ends(files[k].name, ".bin"));
            if (r) { sweep(in); return r; }
        }
        int here = !stat(to, &st);
        if (!here && rename(in, to)) { nlog("couldn't put %s on the card", to); sweep(in); return G_CARD; }
        for (int k = i; k < nfiles; k++) {
            if (!files[k].need || strcmp(files[k].dir, dir)) continue;
            files[k].need = 0;
            if (!here) continue;
            snprintf(p, sizeof(p), "%s/%s", in, files[k].name); snprintf(q, sizeof(q), "%s/%s", to, files[k].name);
            if (rename(p, q)) { nlog("couldn't put %s on the card", q); sweep(in); return G_CARD; }
        }
        if (here) sweep(in);
        if (here) got.better++; else got.fresh++;
        size_t l = strlen(got.names);
        if (l + strlen(dir) + 3 < sizeof(got.names)) snprintf(got.names + l, sizeof(got.names) - l, "%s%s", l ? ", " : "", dir);
        nlog("%s: %s", here ? "changed" : "new", dir);
    }
    if (app) {      /* launch.sh puts it in place next time, and takes it back out if it won't run */
        r = fetch(app_sha, app_size, "hatchery.part", 0);
        if (r) { unlink("hatchery.part"); return r; }
        if (rename("hatchery.part", "hatchery.new")) return G_CARD;
        got.app = 1; snprintf(got.version, sizeof(got.version), "%s", app_v);
        nlog("HATCHERY %s is ready for next time", app_v);
    }
    sync();
    return G_OK;
}

static void *work(void *u)
{
    (void)u;
    int r = visit();
    got.result = r;
    nlog("getting new ones ended: %d (%d new, %d changed, app %d)", r, got.fresh, got.better, got.app);
    phase = G_DONE;
    running = 0;
    return NULL;
}

int get_start(const char *firmwares, const char *path)
{
    int no = 0;
    if (!atomic_compare_exchange_strong(&running, &no, 1)) return 0;
    snprintf(root, sizeof(root), "%s", firmwares); snprintf(base, sizeof(base), "%s", path);
    memset(&got, 0, sizeof(got));
    stop = 0; came = 0; total = 0; phase = G_LOOKING;
    nlog("looking for new ones");
    pthread_t t;
    if (pthread_create(&t, NULL, work, NULL)) { running = 0; phase = G_IDLE; return 0; }
    pthread_detach(t);
    return 1;
}

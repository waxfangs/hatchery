/* HATCHERY - log file (see log.h) */
#include <stdio.h>
#include <stdarg.h>
#include <time.h>
#include <unistd.h>
#include "log.h"

static FILE *lf;
static double t0;

double now_s(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec / 1e9; }
void nap(double s) { struct timespec t = { (time_t)s, (long)((s - (double)(time_t)s) * 1e9) }; nanosleep(&t, NULL); }

void nlog_open(const char *path) { t0 = now_s(); lf = fopen(path, "w"); }

void nlog(const char *fmt, ...)
{
    char s[600];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(s, sizeof(s), fmt, ap);
    va_end(ap);
    if (lf) {
        fprintf(lf, "%8.2f  %s\n", now_s() - t0, s);   /* one call: two threads write here */
        fflush(lf);
        fsync(fileno(lf));
    }
    printf("%8.2f  %s\n", now_s() - t0, s);
    fflush(stdout);
}

void nlog_close(void) { if (lf) fclose(lf); lf = NULL; }

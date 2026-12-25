/* HATCHERY - hatchery-log.txt, on the card. Every line is timed, and written out before the next thing happens. */
#ifndef LOG_H
#define LOG_H
void nlog_open(const char *path);
void nlog(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void nlog_close(void);
double now_s(void);
void nap(double s);
#endif

/* HATCHERY - fetches one file over https */
#ifndef NET_H
#define NET_H
#include <stdatomic.h>
enum { N_OK, N_OFFLINE, N_SITE, N_STOPPED };   /* got it; not online; online but the site wouldn't; called off */
/* out: malloc'd, n bytes. count goes up as it comes in. stop: set it to call it off */
int net_get(const char *host, const char *path, unsigned char **out, long *n, long max, atomic_long *count, atomic_int *stop);
#endif

/* HATCHERY - fetches new firmwares, and new versions of this app, from the shelf branch of github.com/waxfangs/hatchery.
 * index.txt lists what there is; the files themselves are called by their fingerprints (see tools/shelf.sh). */
#ifndef GET_H
#define GET_H
#define SHELF_HOST "raw.githubusercontent.com"
#define SHELF_PATH "/waxfangs/hatchery/shelf"
enum { G_IDLE, G_LOOKING, G_FETCHING, G_DONE };
enum { G_OK, G_OFFLINE, G_SITE, G_DAMAGED, G_CARD, G_STOPPED };
typedef struct { int result, fresh, better, app; char names[200], version[16]; } Got;   /* fresh: new ones. better: changed ones. app: a new HATCHERY is waiting */
int  get_start(const char *firmwares, const char *path);   /* in the background. 0 if one is still going */
int  get_phase(void);
int  get_percent(void);
void get_stop(void);
const Got *get_got(void);                                  /* after G_DONE */
#endif

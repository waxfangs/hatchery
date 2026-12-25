/* HATCHERY - the screens. No SDL in here, so the tests can press its buttons too. */
#ifndef APP_H
#define APP_H
enum { B_UP, B_DOWN, B_A, B_B, B_X, B_Y, B_LEFT, B_RIGHT, B_L1, B_R1, B_L2, B_R2, B_SELECT, B_START, B_COUNT };
void app_start(const char *firmwares);
void app_press(int b);
void app_tick(void);
void app_draw(void);        /* into px (see gfx.h) */
int  app_open(void);        /* 0 once it wants to close */
enum { S_LIST, S_INFO, S_SEND, S_GET, S_SHOP };
int  app_screen(void);
int  app_repeats(int b);    /* does holding this one down keep pressing it? */
#endif

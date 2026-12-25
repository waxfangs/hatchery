/* HATCHERY - the screens. No SDL in here, so the tests can press its buttons too. */
#ifndef APP_H
#define APP_H
enum { B_UP, B_DOWN, B_A, B_B, B_X, B_COUNT };
void app_start(const char *firmwares);
void app_press(int b);
void app_tick(void);
void app_draw(void);        /* into px (see gfx.h) */
int  app_open(void);        /* 0 once it wants to close */
enum { S_LIST, S_INFO, S_SEND, S_GET };
int  app_screen(void);
#endif

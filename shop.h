/* HATCHERY - the workshop: five parts make an instrument, heard here first. No SDL in here.
 * It plays the same engine.c the synth will run. Making one = writing its recipe into FIRMSHOP's .bin on the card. */
#ifndef SHOP_H
#define SHOP_H
#include <stdint.h>
enum { WS_STAY, WS_CLOSE, WS_MADE };
void ws_open(const char *firmwares);
int  ws_press(int b);
int  ws_repeats(int b);
void ws_tick(void);
void ws_draw(void);
void ws_save(void);                        /* remember the bench for next time */
void ws_silent(int yes);                   /* the Brick gave us no speaker */
int  ws_ours(const uint8_t *img);          /* was this firmware made here? */
void ws_reopen(const char *firmwares, const uint8_t *img);     /* back on the bench */
void ws_discard(const char *dir);          /* throws a made one away: only the three files we wrote */
const char *ws_made(void);                 /* the folder of the last one made */
void ws_audio(int16_t *out, int n);        /* 32 kHz, mono, from the sound thread */
/* img: FIRMSHOP's .bin, changed in place. NULL, or why not */
const char *ws_stamp(uint8_t *img, const uint8_t part[4], int under, uint32_t seed, const char *name);
#endif

/* HATCHERY - everything said to the synth (Behringer JT-4000 Micro).
 * Its update mode is described in the kit: github.com/HelgeSverre/jt4000-sdk, docs/BOOTLOADER.md */
#ifndef JT_H
#define JT_H
#include <stdint.h>

/* how far along we are */
enum { J_IDLE, J_LOOK, J_WAKE, J_CHECK, J_ERASE, J_WRITE, J_START, J_DONE, J_FAIL };
/* how it ended */
enum { R_OK_BACK,        /* sent, and the synth came back by itself */
       R_OK_SWITCH,      /* sent; it wants switching off and on */
       R_CANCELLED,
       R_NOT_FOUND,      /* no synth on the USB port */
       R_TWO,            /* more than one */
       R_NO_UPDATE,      /* asked for update mode, it didn't get there */
       R_NO_WAY_IN,      /* it's there, but the Brick couldn't open it either way */
       R_NO_ANSWER,      /* open, but silent */
       R_NOT_JT,         /* it answered, but not like a JT-4000 Micro */
       R_SWITCH_FIRST,   /* this update session is used up: it needs switching off and on */
       R_STOPPED,        /* it broke off while erasing or writing */
       R_NO_START };     /* written, but it's still in update mode */

enum { JT_NONE, JT_PLAYING, JT_WAITING };   /* not there, running a firmware, or in update mode */
int  jt_look(void);

int  jt_send(const uint8_t *img);  /* starts it in the background; img is copied. 0 if one is still going */
int  jt_phase(void);
int  jt_sent(void);                /* bytes written so far, of FW_SIZE */
int  jt_result(void);
int  jt_busy(void);                /* from jt_send until J_DONE or J_FAIL */
void jt_cancel(void);              /* only works until the moment of erasing; after that it's ignored */
#endif

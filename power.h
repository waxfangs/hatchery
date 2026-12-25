/* HATCHERY - keeps the Brick awake while a firmware is on its way */
#ifndef POWER_H
#define POWER_H
void power_hold(void);      /* no sleeping: not by itself, not by a bump on the power button */
void power_release(void);   /* back to normal */
#endif

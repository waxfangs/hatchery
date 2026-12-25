/* a pretend JT-4000 Micro's update mode, written from the kit's docs/BOOTLOADER.md, just as fussy as the real one:
 *  - each message has to arrive whole, as one packet. If not it freezes until it's switched off
 *  - its decoding carries on from one write to the next and only starts fresh when it's switched on
 *  - it can only write where it has erased */
#ifndef JTSIM_H
#define JTSIM_H
#include <stdint.h>
typedef struct {
    uint32_t cbc[2];
    uint8_t flash[0x18000];
    int state, frozen, erases, writes, started;
    uint32_t addr;
    /* things that go wrong */
    const char *info; int chip; int freeze_at, nack_at, nack_erase, nack_go, silent;
} JtSim;
void jtsim_power(JtSim *s);                                              /* switched on, in update mode */
int  jtsim_packet(JtSim *s, const uint8_t *m, int n, uint8_t *reply);    /* how long the reply is. started turns 1 after Go */
int  jtsim_healthy(const JtSim *s);                                      /* would it start by itself? */
#endif

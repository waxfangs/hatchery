.RECIPEPREFIX = >
CC     ?= gcc
CFLAGS ?= -O2
CFLAGS += -Wall -Wextra -std=gnu11 -D_GNU_SOURCE
ifeq ($(shell uname -m),aarch64)
CFLAGS += -mcpu=cortex-a53
endif

CORE = app.c jt.c fw.c power.c battery.c gfx.c log.c
HDR  = $(wildcard *.h)

hatchery: main.c $(CORE) $(HDR)
> $(CC) $(CFLAGS) $(shell sdl2-config --cflags) -o $@ main.c $(CORE) $(shell sdl2-config --libs) -lpthread -lm

# the Brick Pro's own system: copy the Apps folder onto the SD card
trimui: hatchery
> rm -rf dist && mkdir -p dist/Apps/HATCHERY
> cp -r hatchery README.txt firmwares licenses trimui/launch.sh trimui/config.json trimui/icon.png dist/Apps/HATCHERY/
> chmod +x dist/Apps/HATCHERY/hatchery dist/Apps/HATCHERY/launch.sh

# PC-only: the whole app on a pretend Brick with a pretend JT, both ways in, and everything that can go wrong
PRETEND = -DROOT='"/tmp/hatchery-brick"' -DT_WAKE=2.0 -DT_TTY=.5 -DT_REPLY=.5 -DT_ERASE=1.0 -DT_BACK=1.0 -Wl,--wrap=ioctl
test: test/brick.c test/jtsim.c test/jtsim.h $(CORE) $(HDR)
> $(CC) -g -O1 -fsanitize=address,undefined -Wall -Wextra -std=gnu11 -D_GNU_SOURCE $(PRETEND) -o brick test/brick.c test/jtsim.c $(CORE) -lpthread -lm
> mkdir -p shots && ./brick firmwares/UNDERGLOW/underglow.bin shots

# PC-only: the pieces for test/real-linux.sh
send: test/send.c jt.c fw.c power.c log.c $(HDR)
> $(CC) $(CFLAGS) -o $@ test/send.c jt.c fw.c power.c log.c -lpthread
usbjt: test/usbjt.c test/jtsim.c test/jtsim.h fw.c log.c $(HDR)
> $(CC) $(CFLAGS) -o $@ test/usbjt.c test/jtsim.c fw.c log.c

clean:
> rm -rf hatchery dist brick send usbjt shots

.PHONY: trimui test clean

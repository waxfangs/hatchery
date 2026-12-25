# HATCHERY, notes for whoever works on this next

A new sound or instrument? Read PARTS.md first: we may already have most of it.

| File | What it does |
|---|---|
| main.c | window and buttons (the pad as in ROLL) |
| app.c | the three screens. No SDL, so test/brick.c can press its buttons |
| jt.c | everything said to the synth: finding it, update mode, the serial or direct USB way in, erase, write, start |
| fw.c | is a file safe to send (same checks as the kit's flash.py), and the folders on the card |
| get.c, net.c, sha.c | X: new firmwares and new app versions from the `shelf` branch, https with Mbed TLS built in (from WAND) |
| power.c | keeps the Brick awake while sending |
| shop.c | the workshop (Y): pick four parts, hear them, name it, make it. No SDL; main.c gives it a speaker |
| source/FIRMSHOP/engine.c | the parts themselves. The same file plays in the workshop and in the synth |
| gfx.c, fonts.h, battery.c | from WAND |

Rules that matter
- One message = one USB packet = one write(). If one is split, the synth freezes until it's switched off.
- One visit to update mode is good for one firmware: its decoding only starts fresh at power-on. `mark_used` guards this.
- Nothing is erased before chip ID and info match the Micro. `gate` is the point of no return.
- Behringer's firmware never goes in this repo.

Tests: `make test` (pretend Brick and JT, every screen in shots/). `test/real-linux.sh` (root; the kernel's own USB drivers against a
pretend JT). GitHub runs both, builds DRONE from the kit, and packs the zip.

## Putting out a new firmware
1. New folder in `firmwares/`: one .bin (keep its name the same in later versions), a picture, about.txt. Letters, numbers, spaces, `. _ -` only.
2. Push to main. GitHub checks it, and puts it on the `shelf` branch (tools/shelf.sh). The Brick gets it with X, up to 5 minutes later.
A new app version: raise version.h too, or Bricks won't fetch it. launch.sh swaps it in, and swaps back if it doesn't run for 2 seconds.

Our own firmwares can also live as code: `source/NAME/main.c` plus `firmwares/NAME/` with only the picture and about.txt. GitHub builds the .bin
with the kit, plays it in the emulator, and stops before the shelf if it crashes or uses over 60 % of the chip. TIDEPOOL works this way.

## FIRMSHOP, the workshop
One firmware holds every part. Making an instrument copies FIRMSHOP's .bin and overwrites only the recipe in it (`recipe_t`, found by
its magic), so nothing is compiled and the Brick needs no GitHub for it. The result is an ordinary folder in `firmwares/`, only on that card.
- A behavior never makes sound and a body never keeps time: they meet in `note[]`, `heat`, `cut`, `bend` and `poke()`.
- `under` is a second body, played through the same notes and mixed by `up_now`. A body keeps its own state, so it can't be under itself.
- Bodies 12 to 23 keep all their memory in one struct, W, and 24 to 38 in V. `muddy()` in shop.c lists the noisy bodies the dice shouldn't stack.
- New parts go at the end of their list (engine.c, engine.h's counts, and the names in shop.c). Numbers never change meaning: old instruments reopen.
- Change what a part number means, or `recipe_t`: raise the number in SHOP_MAGIC. Always raise version.h with engine.c, so both sides change together.
- `make shoptest FW=firmshop.bin` walks through it; `./stamp` makes one from the command line. GitHub plays 41 combinations in the emulator.

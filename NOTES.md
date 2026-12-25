# HATCHERY, notes for whoever works on this next

| File | What it does |
|---|---|
| main.c | window and buttons (the pad as in ROLL) |
| app.c | the three screens. No SDL, so test/brick.c can press its buttons |
| jt.c | everything said to the synth: finding it, update mode, the serial or direct USB way in, erase, write, start |
| fw.c | is a file safe to send (same checks as the kit's flash.py), and the folders on the card |
| power.c | keeps the Brick awake while sending |
| gfx.c, fonts.h, battery.c | from WAND |

Rules that matter
- One message = one USB packet = one write(). If one is split, the synth freezes until it's switched off.
- One visit to update mode is good for one firmware: its decoding only starts fresh at power-on. `mark_used` guards this.
- Nothing is erased before chip ID and info match the Micro. `gate` is the point of no return.
- Behringer's firmware never goes in this repo.

Tests: `make test` (pretend Brick and JT, every screen in shots/). `test/real-linux.sh` (root; the kernel's own USB drivers against a
pretend JT). GitHub runs both, builds DRONE from the kit, and packs the zip.

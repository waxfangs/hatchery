HATCHERY
========
Puts new firmwares on a Behringer JT-4000 Micro, straight from the TrimUI Brick Pro.

Plug in
  JT-4000 Micro -> USB cable -> adapter -> the Brick's USB-C data port (the one ROLL uses). Switch the JT on.

Buttons
  D-pad   up and down the list
  A       open a firmware, then send it
  X       get new firmwares over Wi-Fi (on the list)
  Y       FIRMSHOP, the workshop (on the list)
  B       back (does nothing while a firmware is going across)

New ones over Wi-Fi
  X fetches whatever is new on github.com/waxfangs/hatchery, and new versions of this app too (close it and open it
  again to change over). It only looks when you press X. Folders you made yourself are never touched.

FIRMSHOP, the workshop
  Up and down choose a slot, left and right change the part. You hear it straight away.
  UNDER is a second sound beneath the first: it stirs when you push, and comes up when you leave the instrument alone.
  Y throws the dice.
  SELECT keeps the part you're on, so the dice leave it alone. ROLLS, at the bottom, goes back through earlier throws.
  L1 R1 and L2 R2 are the instrument's two knobs, X touches a key, START presses its buttons in turn, then its SELECT.
  A names it (D-pad picks letters) and makes it. It joins the list as a real firmware: press A to send it to the JT,
  Y to change it (that makes a second one), X twice to throw it away. The bench is as you left it next time.

If it stops partway
  That's fixable. Switch the JT off, hold OSC + SETTINGS, switch it on, and send again.

Adding a firmware by hand
  Make a new folder in Apps/HATCHERY/firmwares and put these in it:
    the firmware    any name ending in .bin (just one)
    a picture       .png or .jpg
    about.txt       first line: its name. Then one or two lines about it.
  It shows up by itself.

The way home (STOCK)
  Behringer's own firmware can't be shared here. Put your copy of JT-4000_INTFLASH_CRY_V115.bin
  in Apps/HATCHERY/firmwares/STOCK.

If something's wrong
  hatchery-log.txt and launch-log.txt in Apps/HATCHERY say what happened.

Unofficial: nothing to do with Behringer. Sending a firmware replaces the one on the synth, and its presets may go with it.
Thanks to Helge Sverre's jt4000-sdk, which worked out how all this goes, and for DRONE. (Licences are in the licenses folder.)

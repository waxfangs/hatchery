HATCHERY
========
Puts new firmwares on a Behringer JT-4000 Micro, straight from the TrimUI Brick Pro.

Plug in
  JT-4000 Micro -> USB cable -> adapter -> the Brick's USB-C data port (the one ROLL uses). Switch the JT on.

Buttons
  D-pad   up and down the list
  A       open a firmware, then send it
  B       back (does nothing while a firmware is going across)

If it stops partway
  That's fixable. Switch the JT off, hold OSC + SETTINGS, switch it on, and send again.

Adding a firmware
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

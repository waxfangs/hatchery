#!/bin/sh
# as root, from the main folder: the wire code against a pretend JT that the kernel itself finds (see usbjt.c)
A=firmwares/UNDERGLOW/underglow.bin; B=${1:-$A}; bad=0
modprobe vhci-hcd || { echo "SKIPPED: this Linux has no vhci-hcd"; exit 0; }
mkdir -p /dev/snd; modprobe cdc-acm
ID=127d; BACK=0
# no USB MIDI in this Linux? Then begin in update mode, and it can't be seen coming back as a synth
modprobe snd-usb-audio 2>/dev/null || { echo "no USB MIDI here: starting in update mode"; UPDATE_MODE=1; export UPDATE_MODE; ID=127e; BACK=1; }
round() {   # name, the result it should give, which way in, firmware
    echo; echo "######## $1"
    ./usbjt $A > usbjt.txt 2>&1 & J=$!
    i=0; while [ $i -lt 50 ] && ! grep -qs $ID /sys/bus/usb/devices/*/idProduct; do sleep .2; i=$((i+1)); done; sleep 1
    ./send "$4"; r=$?
    grep -q "WAY IN: $3" send-log.txt && [ $r = "$2" ] && echo "######## good" || { echo "######## FAILED (result $r, wanted $2 by $3)"; bad=1; cat usbjt.txt; dmesg | tail -40; }
    grep started usbjt.txt
    kill $J; wait $J 2>/dev/null; sleep 1
}
round "serial port" $BACK "serial port" "$B"
FREEZE_AT=30000; export FREEZE_AT; round "serial port, it freezes partway" 10 "serial port" "$B"; unset FREEZE_AT
K=$(modinfo -n cdc-acm); rmmod cdc_acm; mv "$K" /tmp/hidden.ko; depmod     # (hidden, or Linux just loads it again)
round "no serial support in this Linux: direct USB" $BACK "direct USB" "$B"
FREEZE_AT=30000; export FREEZE_AT; round "direct USB, it freezes partway" 10 "direct USB" "$B"; unset FREEZE_AT
mv /tmp/hidden.ko "$K"; depmod
exit $bad

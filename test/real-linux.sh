#!/bin/sh
# as root, from the main folder: the wire code against a pretend JT that the kernel itself finds (see usbjt.c)
A=firmwares/UNDERGLOW/underglow.bin; B=${1:-$A}; bad=0
modprobe vhci-hcd || { echo "SKIPPED: this Linux has no vhci-hcd"; exit 0; }
modprobe snd-usb-audio; modprobe cdc-acm; mkdir -p /dev/snd
round() {   # name, the result it should give, which way in, firmware
    echo; echo "######## $1"
    ./usbjt $A > usbjt.txt 2>&1 & J=$!
    i=0; while [ $i -lt 50 ] && ! grep -qs 1397:127d /proc/asound/card*/usbid; do sleep .2; i=$((i+1)); done; sleep 1
    ./send "$4"; r=$?
    grep -q "WAY IN: $3" send-log.txt && [ $r = "$2" ] && echo "######## good" || { echo "######## FAILED (result $r, wanted $2 by $3)"; bad=1; cat usbjt.txt; dmesg | tail -40; }
    kill $J; wait $J 2>/dev/null; sleep 1
}
round "serial port" 0 "serial port" "$B"
FREEZE_AT=30000; export FREEZE_AT; round "serial port, it freezes partway" 10 "serial port" "$B"; unset FREEZE_AT
rmmod cdc_acm; echo "install cdc_acm /bin/false" > /etc/modprobe.d/no-acm.conf
round "no serial support in this Linux: direct USB" 0 "direct USB" "$B"
FREEZE_AT=30000; export FREEZE_AT; round "direct USB, it freezes partway" 10 "direct USB" "$B"; unset FREEZE_AT
rm /etc/modprobe.d/no-acm.conf
exit $bad

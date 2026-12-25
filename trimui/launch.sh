#!/bin/sh
# HATCHERY on the stock TrimUI system (Brick Pro). Its logs stay in this folder.
DIR="$(cd "$(dirname "$0")" && pwd)"
cd "$DIR" || exit 1
export LD_LIBRARY_PATH="$DIR/lib:/usr/trimui/lib:/usr/lib:$LD_LIBRARY_PATH"
export HOME="$DIR"
# a new HATCHERY came in over Wi-Fi? Put it in place. If it never got going last time, go back to the old one.
if [ -f trying ] && [ -f hatchery.old ]; then mv -f hatchery.old hatchery; rm -f trying hatchery.new; echo "$(date) the new version wouldn't run, went back" >> update-log.txt
elif [ -f hatchery.new ]; then cp -f hatchery hatchery.old && sync && : > trying && mv -f hatchery.new hatchery && sync; fi
chmod +x ./hatchery 2>/dev/null
for l in hatchery-log launch-log; do [ -f $l.txt ] && mv -f $l.txt $l-last-time.txt; done
# the driver for USB serial ports, if this system keeps it as a separate file
[ -d /sys/bus/usb/drivers/cdc_acm ] || modprobe cdc_acm >/dev/null 2>&1 || modprobe cdc-acm >/dev/null 2>&1
{
    echo "=== HATCHERY $(date)"; uname -a
    [ -d /sys/bus/usb/drivers/cdc_acm ] && echo "USB SERIAL DRIVER: yes" || echo "USB SERIAL DRIVER: no"
    ls -d /dev/bus/usb >/dev/null 2>&1 && echo "DIRECT USB: yes" || echo "DIRECT USB: no /dev/bus/usb"
    zcat /proc/config.gz 2>/dev/null | grep -E "CONFIG_(USB_ACM|USB_DEVICEFS|USB_SERIAL|SND_USB_AUDIO|PM_WAKELOCKS|PM_AUTOSLEEP)[= ]"
    for d in /sys/class/power_supply/*; do echo "power: $d $(cat $d/type $d/capacity $d/status 2>/dev/null | tr '\n' ' ')"; done
} > launch-log.txt 2>&1
./hatchery >> launch-log.txt 2>&1
echo "=== exit $?" >> launch-log.txt
# the app ended unexpectedly while keeping the Brick awake? Let it sleep again.
[ -f /tmp/hatchery-made-stay-awake ] && rm -f /tmp/stay_awake /tmp/hatchery-made-stay-awake
echo hatchery > /sys/power/wake_unlock 2>/dev/null
dmesg 2>/dev/null | grep -iE "usb|acm|tty" | tail -n 40 >> launch-log.txt
sync

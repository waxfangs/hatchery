#!/bin/sh
# does launch.sh put a new version in place, keep it if it runs, and take it back out if it doesn't?
D=/tmp/hatchery-launch; rm -rf $D; mkdir -p $D; cp trimui/launch.sh $D; bad=0
is() { [ "$2" = "$3" ] && echo "good: $1" || { echo "FAILED: $1 ($2, not $3)"; bad=1; }; }
app() { printf '#!/bin/sh\necho %s >> ran\n%s\n' "$1" "$2" > $D/$3; }
app one "rm -f trying" hatchery; sh $D/launch.sh; is "plain start" "$(tail -1 $D/ran)" one
app two "rm -f trying" hatchery.new; sh $D/launch.sh; is "new one runs" "$(tail -1 $D/ran)" two; sh $D/launch.sh; is "and stays" "$(tail -1 $D/ran)" two
app three "exit 1" hatchery.new; sh $D/launch.sh; is "a broken one is tried" "$(tail -1 $D/ran)" three; sh $D/launch.sh; is "then the last good one is back" "$(tail -1 $D/ran)" two
sh $D/launch.sh; is "and stays" "$(tail -1 $D/ran)" two; [ ! -f $D/trying ]; is "nothing left over" $? 0
rm -rf $D; exit $bad

# reset.sh [base|pasta] : the same Cue history before each measurement (state.json, pictures)
. /home/claude/e2e/env.sh
pkill -f 'Cue.exe --log'; sleep 1
mv "$APPD" "$APPD.old.$$.$RANDOM" && cp -a /home/claude/e2e/appdata-${1:-base} "$APPD"

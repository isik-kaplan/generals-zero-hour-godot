#!/bin/bash
# The whole game in Godot on the Mac without a window or sound. usage: appmac.sh <name> "<steps>" [options...] -> out/<name>.log
R="$HOME/zh-engine"; N=$1; ST=$2; shift 2
perl -e 'alarm 100; exec @ARGV' /Applications/Godot.app/Contents/MacOS/Godot --headless --audio-driver Dummy --path "${TREE:-$R}/godot" -- size=1600x900 user="$R/out/app-user-$N" script="$ST quit" ${TREE:+game="$R/run-full/"} "$@" > "$R/out/$N.log" 2>&1; E=$?
grep -E 'handle_crash|^\[[0-9]+\] |^APP|^live|SCRIPT ERROR|SHADER ERROR|texture missing|^cannot' "$R/out/$N.log" | head -28 | cut -c1-170
# Exit code 0 alone proves nothing: Godot also ends with 0 when the game never started.
if grep -q '^APP first picture' "$R/out/$N.log" && [ $E = 0 ]; then echo "$N exit 0"; else echo "$N FAILED (exit $E, $(grep -c '^APP first picture' "$R/out/$N.log") first pictures), see out/$N.log"; exit 1; fi

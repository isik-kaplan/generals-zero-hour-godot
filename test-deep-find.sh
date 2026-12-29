#!/bin/bash
# Two versions of match_test in the same battle: finds the first step, unit and part that differ. No window, no sound.
# usage: bash test-deep-find.sh <match_test A> <match_test B> <battle of test-deep-battles.txt> [step to look at by hand]
# EVERY=100: a difference that is gone again before the next look is not seen; EVERY=1 sees all, but takes several times as long.
# ENV_A, ENV_B: environment for one side only, as "NAME=value" (for tests of this tool: ENV_B='ZHE_DEEP_BREAK=...').
R="$HOME/zh-engine"; O="$R/out/deep-find-$$"; mkdir -p "$O/ua" "$O/ub"; trap 'rm -rf "$O"' EXIT
IFS='|' read -r n g map seed steps players armies < <(grep "^$3|" "$R/test-deep-battles.txt"); [ -n "$map" ] || { echo "no battle $3"; exit 2; }
one(){ local side=$1 exe=$2 extra=$3 last=$4; shift 4; ( cd "$R/run"; env ZHE_ARMIES="$armies" ${extra:+"$extra"} "$@" nice -n 19 "$exe" -battle "$R/run/" "$R/run/ZH_Generals/" "$O/u$side/" -aiMatch "Maps\\$map.map" -aiMatchSeed "$seed" -aiMatchFrames "$last" -aiMatchPlayers "$players" ) > "$O/$side.log" 2>/dev/null; }
both(){ local last=$1; shift; one a "$A" "$ENV_A" "$last" "${@//SIDE/a}" & one b "$B" "$ENV_B" "$last" "${@//SIDE/b}" & wait; }
A=$(cd "$(dirname "$1")" && pwd)/$(basename "$1"); B=$(cd "$(dirname "$2")" && pwd)/$(basename "$2"); at=$4; E=${EVERY:-100}
if [ -z "$at" ]; then
 both "$steps" ZHE_DEEP="$E"; for x in a b; do grep -q '^done ' "$O/$x.log" && grep -q '^deep=' "$O/$x.log" || { echo "$x did not run to the end: $(tail -1 "$O/$x.log" | cut -c1-120)"; exit 2; }; done; s=$(python3 "$R/test-deep-compare.py" step "$O/a.log" "$O/b.log"); [ -n "$s" ] || { echo "no difference in $(grep -c '^deep=' "$O/a.log") samples"; exit 0; }
 from=$((s > E ? s - E + 1 : 1)); both "$s" ZHE_DEEP="$from-$s"; at=$(python3 "$R/test-deep-compare.py" step "$O/a.log" "$O/b.log")
 [ -n "$at" ] || { echo "different at step $s, but not when every step from $from is looked at: the looking itself changes something, or the runs are not repeatable"; exit 1; }
fi
both "$at" ZHE_DEEP_TEXT="$at,$O/SIDE.txt"
echo "first different step: $at"; python3 "$R/test-deep-compare.py" text "$O/a.txt" "$O/b.txt"; exit 1

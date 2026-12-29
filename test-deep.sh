#!/bin/bash
# Battles with every army on eight more maps, compared far below EA's checksum: every value a saved game would hold, the groups, the route map and
# the computer players' view, hashed every 100 steps (next/gx/Godot/test-deep.inl). No window, no sound.
# usage: AGENT=<name> bash test-deep.sh [group 1-4 | all]    SAVE=1 stores new references. EXE=<match_test> uses another program.
# SEEN=1 also writes to the log which classes and kinds of units took part.
# One group runs two programs at once. When something differs: test-deep-find.sh <good match_test> <new match_test> <battle>
R="$HOME/zh-engine"; REF="$R/reference/deep"; O="$R/out/deep${AGENT:+-$AGENT}"; mkdir -p "$O" "$REF"; T="${EXE:-$R/agents/${AGENT:-next}/match_test}"; ok=1
run(){ mkdir -p "$O/u$1"; ( cd "$R/run"; [ -n "$SEEN" ] && export ZHE_DEEP_SEEN=1; ZHE_ARMIES="$6" ZHE_DEEP=100 nice -n 19 "$T" -battle "$R/run/" "$R/run/ZH_Generals/" "$O/u$1/" -aiMatch "Maps\\$2.map" -aiMatchSeed "$3" -aiMatchFrames "$4" -aiMatchPlayers "$5" ) > "$O/$1.log" 2>/dev/null; }
G=${1:-all}; [ "$G" = all ] && G="1 2 3 4"
for g in $G; do
 names=(); while IFS='|' read -r n h map seed steps players armies; do [ "$h" = "$g" ] || continue; names+=("$n"); rm -f "$O/$n.log"; run "$n" "$map" "$seed" "$steps" "$players" "$armies" & done < <(grep -v '^#' "$R/test-deep-battles.txt"); wait
 for n in "${names[@]}"; do
  L="$O/$n.log"; grep -E '^(frame|deep)=' "$L" > "$O/$n.now"
  if ! grep -q '^done ' "$L" || ! grep -q '^deep=' "$L"; then ok=0; echo "$n: DID NOT RUN TO THE END: $(tail -1 "$L" | cut -c1-120)"
  elif grep -q 'there is no army' "$L"; then ok=0; echo "$n: $(grep -m1 'there is no army' "$L")"
  elif [ -n "$SAVE" ]; then cp "$O/$n.now" "$REF/$n.txt"; echo "$n: saved, $(grep -c '^deep=' "$REF/$n.txt") samples"
  elif [ ! -f "$REF/$n.txt" ]; then ok=0; echo "$n: no reference"
  elif cmp -s "$O/$n.now" "$REF/$n.txt"; then echo "$n: same, $(grep -c '^deep=' "$REF/$n.txt") samples"
  else ok=0; echo "$n: DIFFERENT, $(python3 "$R/test-deep-compare.py" lines "$REF/$n.txt" "$O/$n.now")"; fi
 done
done
[ $ok = 1 ] && echo PASS || { echo FAILED; exit 1; }

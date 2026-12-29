#!/bin/bash
# Stage 1 check: two runs of the same AI match must print identical checksums, and another seed must differ.
# usage: test-determinism.sh [frames] [map]
Z="$HOME/zh-engine"; EXE="${EXE:-$Z/gx/build/macos-vulkan/GeneralsMD/GeneralsXZH}"
FRAMES="${1:-9000}"; MAP="${2:-Maps\\Alpine Assault.map}"
OUT="$Z/out/$(date +%H%M%S)-$$"; mkdir -p "$OUT"
[ -x "$EXE" ] || { echo "no engine at $EXE"; exit 1; }
export CNC_GENERALS_ZH_PATH="$Z/run/" CNC_GENERALS_PATH="$Z/run/ZH_Generals/"
one() { # name seed
  mkdir -p "$OUT/user-$1"
  ( cd "$Z/run" && ZHE_USER_DATA="$OUT/user-$1" "$EXE" -headless -aiMatch "$MAP" -aiMatchSeed "$2" -aiMatchFrames "$FRAMES" -aiMatchPlayers "${PLAYERS:-2}" > "$OUT/$1.log" 2> "$OUT/$1.err"; echo $? > "$OUT/$1.exit" )
}
one a 1 & one b 1 & one c 2 & wait
for n in a b c; do grep '^frame=' "$OUT/$n.log" > "$OUT/$n.crc"; echo "$n: exit $(cat "$OUT/$n.exit"), $(wc -l < "$OUT/$n.crc" | tr -d ' ') checksums, $(grep '^done' "$OUT/$n.log"), last: $(tail -1 "$OUT/$n.crc")"; done
echo "logs: $OUT"; ok=1
[ -s "$OUT/a.crc" ] || { echo "FAIL: no checksums"; ok=0; }
cmp -s "$OUT/a.crc" "$OUT/b.crc" && echo "same seed: identical" || { echo "FAIL: same seed differs at: $(diff "$OUT/a.crc" "$OUT/b.crc" | sed -n 2p)"; ok=0; }
cmp -s "$OUT/a.crc" "$OUT/c.crc" && { echo "FAIL: another seed gave the same checksums, so the check proves nothing"; ok=0; } || echo "other seed: differs, as it should"
[ $ok = 1 ] && echo PASS || { echo FAILED; exit 1; }

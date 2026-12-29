#!/bin/bash
# Real online match on this machine, without windows: one game process per person, connected through the relay.
# usage: test-online.sh <humans> <ai> <turns> [map] [loss percent of the last person]
Z="$HOME/zh-engine"; H=${1:-2}; A=${2:-0}; T=${3:-1200}; MAP="${4:-Maps\\Alpine Assault.map}"; LOSS=${5:-0}
OUT="$Z/out/online-$(date +%H%M%S)-$$"; mkdir -p "$OUT"; PORT=$((20000 + $$ % 20000))
"$Z/net/relay" $PORT $H > "$OUT/relay.log" & R=$!
sleep 0.5; P=()
for i in $(seq 0 $((H-1))); do
  mkdir -p "$OUT/user$i"; TOKEN=$(awk -v i=$i '$1=="player" && $2==i && $3=="token"{print $4}' "$OUT/relay.log")
  L=0; [ $i = $((H-1)) ] && L=$LOSS
  [ -n "$HOSTILE" ] && [ $i = $((H-1)) ] && export ZHE_HOSTILE=1
  "$Z/gx/build/macos-vulkan/Godot/match_test" "$Z/run/" "$Z/run/ZH_Generals/" "$OUT/user$i" "$MAP" $H $A $i 5 $T 127.0.0.1 $PORT $TOKEN $L > "$OUT/p$i.log" 2> "$OUT/p$i.err" & P+=($!)
done
wait "${P[@]}"; kill $R 2>/dev/null
ok=1; sed -i '' 's/token .*/token (removed)/' "$OUT/relay.log"
for i in $(seq 0 $((H-1))); do grep '^turn=' "$OUT/p$i.log" > "$OUT/p$i.crc"; echo "player $i: $(grep -E '^(done|match over|TIMEOUT|cannot)' "$OUT/p$i.log" | tr '\n' ' ') last $(tail -1 "$OUT/p$i.crc")"
  [ -s "$OUT/p$i.crc" ] || ok=0; [ "$(tail -1 "$OUT/p$i.crc")" = "$(tail -1 "$OUT/p0.crc")" ] || ok=0
  cat "$OUT/p$i.crc"; done > "$OUT/all"; grep '^player' "$OUT/all"
echo "turns where the machines disagree: $(grep '^turn=' "$OUT/all" | sort -u | cut -d' ' -f1 | sort | uniq -d | wc -l | tr -d ' '), first: $(grep '^turn=' "$OUT/all" | sort -u | cut -d' ' -f1 | sort -t= -k2 -n | uniq -d | head -1)"
grep DESYNC "$OUT/relay.log" && ok=0; [ "$(grep '^turn=' "$OUT/all" | sort -u | cut -d' ' -f1 | uniq -d | wc -l)" -eq 0 ] || ok=0
echo "$OUT"; [ $ok = 1 ] && echo PASS || { echo FAILED; exit 1; }

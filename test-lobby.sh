#!/bin/bash
# Online match through the engine's own multiplayer path on this machine, without windows or sound.
# usage: test-lobby.sh <people> <computers> <seconds> [map] [loss percent of the last person] [steps of the last person...]
Z="$HOME/zh-engine"; H=${1:-2}; A=${2:-0}; T=${3:-50}; MAP="${4:-Maps\\Twilight Flame\\Twilight Flame.map}"; LOSS=${5:-0}; shift 5 2>/dev/null; STEPS=("$@")
# AGENT=<name> uses that agent's build instead of the stable one
B="$Z/gx/build/macos-vulkan/Godot/app_test"; [ -n "$AGENT" ] && B="$Z/agents/$AGENT/app_test"
# ALL=<step>: a step for everybody else, for example monkey=30000
OUT="$Z/out/lobby-$(date +%H%M%S)-$$"; mkdir -p "$OUT"; P=(); SEED=$RANDOM; BAD=0; export ZHE_PORT=$((20000 + $$ % 20000))
for i in $(seq 0 $((H-1))); do
  mkdir -p "$OUT/user$i"; L=0; S=($ALL); [ $i = $((H-1)) ] && { L=$LOSS; S=("${STEPS[@]}"); }
  ZHE_NET_LOG=1 ${LLDB:+lldb --batch -o run -k "bt 30" -k quit --} "$B" "$Z/run-full/" "$Z/run-full/ZH_Generals/" "$OUT/user$i/" "$T" "lan=$MAP|$i|$H|$A|$SEED|$L" "${S[@]}" > "$OUT/p$i.log" 2> "$OUT/p$i.err" & P+=($!)
done
for p in "${P[@]}"; do wait "$p" || { echo "exit $?"; BAD=1; }; done
for i in $(seq 0 $((H-1))); do echo "player $i: $(grep -c ^NET "$OUT/p$i.log") checks, last: $(grep ^NET "$OUT/p$i.log" | tail -1)"; grep -h '^ZHE' "$OUT/p$i.err" | sort | uniq -c | head -5; done
python3 - "$OUT" "$H" "$BAD" <<'E2'
import re,sys
runs=[dict(re.findall(r'NET frame=(\d+) crc=(\w+)',open(f'{sys.argv[1]}/p{i}.log').read())) for i in range(int(sys.argv[2]))]
common=[f for f in set().union(*runs) if sum(f in r for r in runs)>1]; bad=[f for f in common if len({r[f] for r in runs if f in r})>1]
print('checks shared by two or more:',len(common),' different:',len(bad), sorted(map(int,bad))[:3]); print('PASS' if common and not bad and sys.argv[3]=='0' else 'FAILED')
E2
grep -H ^LEFT "$OUT"/p?.log | sed "s/.*\/\(p[0-9]\).log/\1/"
echo "$OUT"

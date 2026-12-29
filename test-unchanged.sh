#!/bin/bash
# OLD=1 checks the old route behaviour (ZHE_OLD_ROUTES). SAVE=1 stores the results as the new reference. AGENT=<name> uses that agent's build.
# EXE=<GeneralsXZH> runs the old program with the graphics drivers instead of match_test.
# After a change that must not alter the simulation: five battles, compared with the known checksums. About a minute.
R="$HOME/zh-engine"; REF="$R/reference"; [ -n "$OLD" ] && { export ZHE_OLD_ROUTES=1; REF="$R/reference/old-routes"; }; O="$R/out/unchanged${AGENT:+-$AGENT}"; mkdir -p "$O"; T="$R/agents/${AGENT:-lead}/match_test"
run(){ mkdir -p "$O/u$1"; rm -f "$O/$1.log"; local a=(-aiMatch "$2" -aiMatchSeed $3 -aiMatchFrames $4 -aiMatchPlayers $5); (cd "$R/run"
 if [ -n "$EXE" ]; then ZHE_USER_DATA="$O/u$1" CNC_GENERALS_ZH_PATH="$R/run/" CNC_GENERALS_PATH="$R/run/ZH_Generals/" "$EXE" -headless "${a[@]}"; else "$T" -battle "$R/run/" "$R/run/ZH_Generals/" "$O/u$1/" "${a[@]}"; fi > "$O/$1.log" 2>/dev/null); }
run tw1 'Maps\Twilight Flame.map' 1 12000 7 & run tw2 'Maps\Twilight Flame.map' 2 12000 7 & run alp2 'Maps\Alpine Assault.map' 2 36000 2 & run bear1 'Maps\Bear Town Beatdown.map' 1 15000 4 & run def1 'Maps\Defcon6.map' 1 9000 6 & wait
if [ -n "$SAVE" ]; then for n in tw1 tw2 alp2 bear1 def1; do grep -q "^frame=" "$O/$n.log" || { echo "$n gave no checksums, nothing saved"; exit 1; }; done; for n in tw1 tw2 alp2 bear1 def1; do grep "^frame=" "$O/$n.log" > "$REF/$n.crc"; done; fi
ok=1; for n in tw1 tw2 alp2 bear1 def1; do
 if ! grep -q '^frame=' "$O/$n.log"; then ok=0; echo "$n: DID NOT RUN: $(head -1 "$O/$n.log" | cut -c1-120)"
 elif cmp -s <(grep '^frame=' "$O/$n.log") "$REF/$n.crc"; then echo "$n: same, $(wc -l < "$REF/$n.crc" | tr -d ' ') samples; $(grep '^timing' "$O/$n.log")"
 else ok=0; echo "$n: DIFFERENT $(diff <(grep '^frame=' "$O/$n.log") "$REF/$n.crc" | grep -m1 '^[<>]')"; fi; done
[ $ok = 1 ] && echo PASS || { echo FAILED; exit 1; }

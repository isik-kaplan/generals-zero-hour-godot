#!/bin/bash
# The battles of test-deep-battles.txt again, with things changed that must not matter: every value of every 100th step must stay the same.
# usage: AGENT=<name> bash test-deep-chance.sh memory|scribble|names|before|drawing|local|events [times] [battle ...]
#   memory    random blocks are allocated and freed after every step (another seed every time)
#   scribble  new and freed memory is filled with patterns by the Mac's allocator
#   names     the names of the teams were first used in another order, as after other matches in the same session
#   before    another match was played first in the same session
#   drawing   other detail levels, shadows, trees, particles, changing during the battle
#   events    upgrades, sales, captures, new teams, deaths and defeats in the middle of attacks (SEED=1), with "memory" and every second time "scribble"
#   local     the first two armies belong to people who do nothing: seen from the first and from the second computer, with "events"
# Compared with reference/deep; "events", "local" and "drawing" with a run of their own. EXE=<match_test> uses another program. Two programs at once, no window, no sound.
R="$HOME/zh-engine"; O="$R/out/chance${AGENT:+-$AGENT}"; T="${EXE:-$R/agents/${AGENT:-next}/match_test}"; K="$1"; N="${2:-2}"; shift; shift; S="${SEED:-1}"; mkdir -p "$O"; ok=1
W=("$@"); [ ${#W[@]} = 0 ] && W=($(grep -v '^#' "$R/test-deep-battles.txt" | cut -d'|' -f1))
one(){ # battle, number of the run, environment
 local n="$1" i="$2"; shift 2; IFS='|' read -r _ _ map seed steps players armies < <(grep "^$n|" "$R/test-deep-battles.txt"); mkdir -p "$O/u$n$i"
 ( cd "$R/run"; env ZHE_ARMIES="$armies" ZHE_DEEP=100 "$@" nice -n 19 "$T" -battle "$R/run/" "$R/run/ZH_Generals/" "$O/u$n$i/" -aiMatch "Maps\\$map.map" -aiMatchSeed "$seed" -aiMatchFrames "${STEPS:-$steps}" -aiMatchPlayers "$players" ) > "$O/$K-$n-$i.log" 2>/dev/null
}
values(){ if [ "$K" = names ] || [ "$K" = before ]; then grep -E '^(frame|deep|event)=' "$1" | sed -E 's/ (all|teams)=[0-9A-F]*//g'; else grep -E '^(frame|deep|event)=' "$1"; fi; } # teams are saved in the order of the numbers of their names, and only saved
for n in "${W[@]}"; do
 rm -f "$O/$K-$n-"*; [ "$K" = names ] && { rm -f "$O/names-$n"; STEPS=30 one "$n" 0 ZHE_CHANCE_NAMES="$O/names-$n"; }
 [ "$K" = drawing ] && one "$n" 0 ZHE_CHANCE_DRAWING=0
 for ((i = 1; i <= N; i += 2)); do
  for j in $i $((i + 1)); do [ $j -le $N ] || continue
   case "$K" in
    memory) one "$n" $j ZHE_CHANCE_MEMORY=$j & ;;
    scribble) one "$n" $j MallocPreScribble=1 MallocScribble=1 & ;;
    names) one "$n" $j ZHE_CHANCE_NAMES="$O/names-$n" & ;;
    before) one "$n" $j ZHE_CHANCE_BEFORE="$([ $((j % 2)) = 1 ] && echo 'Winter Wolf|5|1500|2' || echo 'Tournament Desert|6|3000|2')" & ;;
    drawing) one "$n" $j ZHE_CHANCE_DRAWING=$j & ;;
    local) one "$n" $j ZHE_EVENTS=$S ZHE_CHANCE_LOCAL=$(((j - 1) % 2)) & ;;
    events) if [ $((j % 2)) = 0 ]; then one "$n" $j ZHE_EVENTS=$S ZHE_CHANCE_MEMORY=$j MallocPreScribble=1 MallocScribble=1 & else one "$n" $j ZHE_EVENTS=$S ZHE_CHANCE_MEMORY=$j & fi ;;
    *) echo "unknown: $K"; exit 2 ;;
   esac
  done; wait
 done
 same=0; REF="$R/reference/deep/$n.txt"; [[ "$K" = events || "$K" = local ]] && REF="$O/$K-$n-1.log"
 [ "$K" = drawing ] && { REF="$O/$K-$n-0.log"; grep -q '^done ' "$REF" || { echo "$n: the run without changes did not end"; ok=0; continue; }; } # without the damage effects, whose numbers differ between two computers
 for ((i = 1; i <= N; ++i)); do L="$O/$K-$n-$i.log"
  if ! grep -q '^done ' "$L"; then echo "$n $i: DID NOT RUN TO THE END: $(tail -1 "$L" | cut -c1-120)"; continue; fi
  values "$L" > "$O/now"; values "$REF" > "$O/ref"; [ -n "$STEPS" ] && { head -$(wc -l < "$O/now") "$O/ref" > "$O/ref2"; mv "$O/ref2" "$O/ref"; }
  if cmp -s "$O/ref" "$O/now"; then same=$((same + 1)); else echo "$n $i: DIFFERENT, $(python3 "$R/test-deep-compare.py" lines "$O/ref" "$O/now")"; fi
 done
 echo "$n: $same of $N the same$([[ "$K" = events || "$K" = local ]] && echo ", $(grep -c '^event=' "$O/$K-$n-1.log") events, last step $(grep -o '^deep=[0-9]*' "$O/$K-$n-1.log" | tail -1 | cut -d= -f2)")"; [ $same = $N ] || ok=0
done
[ $ok = 1 ] && echo PASS || { echo FAILED; exit 1; }

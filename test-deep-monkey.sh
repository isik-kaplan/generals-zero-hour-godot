#!/bin/bash
# Random clicks, drags and keys with fixed seeds, in a clock of their own (next/gx/Godot/test-deep-clock.inl): the same seed does the same again. No window, no sound.
# usage: AGENT=<name> bash test-deep-monkey.sh <first seed> <last seed> [milliseconds of clicks, 60000]    two programs at once
# WHERE=match (default: a battle between two computer players) | skirmish (a person against the computer) | mission (15 by seed) | menu.
# TWICE=1 runs each seed two times and compares every click and hash. MAP= for match. ONCE=1 does not run a failed seed again under the debugger.
R="$HOME/zh-engine"; O="$R/out/monkey${AGENT:+-$AGENT}"; mkdir -p "$O"; T="$R/agents/${AGENT:-next}/app_test"; W=${WHERE:-match}; MS=${3:-60000}; bad=0
one(){ local s=$1 n="$W-$1" pre=(); shift; rm -rf "$O/u$n"; mkdir -p "$O/u$n"; [ "$W" = match ] && pre=("match=Maps\\${MAP:-Tournament Desert}.map")
 local env=(ZHE_SEED="$s" ZHE_SEED_LOG=1 ZHE_DEEP="${DEEP:-300}") go=("${pre[@]}" playing)
 case $W in menu) go=();; mission) env+=(ZHE_CHECK="until=menu wait=500 mission=$(set -- USA China GLA; shift $((s % 3)); echo "$1"),$((s / 3 % 5 + 1)) until=game,skip");;
 skirmish) env+=(ZHE_CHECK="until=menu wait=500 move=500,300 move=520,310 wait=3000 press=MainMenu.wnd:ButtonSinglePlayer wait=2500 press=MainMenu.wnd:ButtonSkirmish wait=3000 press=SkirmishGameOptionsMenu.wnd:ButtonStart");; esac
 perl -e 'alarm shift; exec @ARGV' "${LIMIT:-240}" env "${env[@]}" nice -n 19 "$@" "$T" "$R/run-full/" "$R/run-full/ZH_Generals/" "$O/u$n/" $((MS / 1000 + ${EXTRA:-300})) "${go[@]}" monkey=$MS wait=1000 finish > "$O/$n.log" 2>&1; echo $? > "$O/$n.exit"; rm -rf "$O/u$n"; }
check(){ local k=$1 L="$O/$W-$1.log" e d; e=$(cat "$O/$W-$k.exit"); d=$(grep -a '^deep=' "$L" | tail -1 | cut -d' ' -f1); d="$(grep -ac '^monkey.* at ' "$L") clicks, last ${d:-no hash}"
 if [ "$e" = 0 ] && grep -aq '^STEPS DONE' "$L"; then echo "$W $k: ok, $d$(grep -aq 'monkey.*not in a match' "$L" && [ "$W" != menu ] && echo ', stopped acting at times')"
 elif [ "$e" = 0 ] && grep -aq '^done:' "$L"; then bad=1; echo "$W $k: THE CLICKS DID NOT BEGIN OR END, $d"
 elif [ "$e" = 0 ]; then echo "$W $k: the program was closed, $d"
 else bad=1; echo "$W $k: FAILED, exit $e (142: no end within ${LIMIT:-240} s), $d"
  [ -n "$ONCE" ] || { LIMIT=300 one $k lldb --batch -o run -k 'bt 40' -k quit --; cp "$L" "$O/$W-$k.stack"; grep -aE '^ *\*? *(thread|frame) #' "$O/$W-$k.stack" | head -24 | cut -c1-220; }; fi; }
lines(){ grep -aE '^(monkey|deep=)' "$O/$W-$1.log"; }
if [ -n "$TWICE" ]; then
 for ((s = $1; s <= ${2:-$1}; ++s)); do one $s; lines $s > "$O/$W-$s.first"; one $s; check $s
  if ! grep -qE '^deep=|interface' "$O/$W-$s.first"; then bad=1; echo "  nothing to compare"
  elif cmp -s "$O/$W-$s.first" <(lines $s); then echo "  the same twice: $(grep -c '^deep=' "$O/$W-$s.first") hashes, $(grep -c interface "$O/$W-$s.first") pictures of the interface, $(grep -c ' at ' "$O/$W-$s.first") clicks"
  else bad=1; echo "  DIFFERENT the second time: $(diff "$O/$W-$s.first" <(lines $s) | sed -n 2p | cut -c1-100)"; fi; done
else for ((s = $1; s <= ${2:-$1}; s += 2)); do one $s & [ $((s + 1)) -le ${2:-$1} ] && one $((s + 1)) & wait; check $s; [ $((s + 1)) -le ${2:-$1} ] && check $((s + 1)); done; fi
[ $bad = 0 ] && echo PASS || { echo FAILED; exit 1; }

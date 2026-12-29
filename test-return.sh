#!/bin/bash
# The program of the second player stops in the middle of an online match. Started again it asks whether to go back. ANSWER=no: declines, the other sees them leave.
cd "$HOME/zh-engine"; O="$PWD/out/net-return-${ANSWER:-yes}"; rm -rf "$O"; mkdir -p "$O/user0" "$O/user1"; export ZHE_NET_LOG=1 ZHE_PORT=$((20000 + $$ % 20000)); M='Maps\Twilight Flame\Twilight Flame.map'
game(){ local i=$1; shift; "agents/${AGENT:-net}/app_test" "$PWD/run-full/" "$PWD/run-full/ZH_Generals/" "$O/user$i/" "$@"; }
play(){ for ((k=0;k<$1;k++)); do echo -n "drag=150,60,1450,600 wait=300 click=$((400+RANDOM%800)),$((100+RANDOM%450)) wait=1500 "; done; }
[ "$ANSWER" = no ] && B=998,583 || B=610,583
game 0 65 "lan=$M|0|2|0|77|0" wait=2000 $(play 32) > "$O/p0.log" 2>&1 & A=$!
game 1 60 "lan=$M|1|2|0|77|0" wait=2000 $(play 8) kill > "$O/p1.log" 2>&1; echo RESTARTED >> "$O/p1.log"
game 1 35 wait=4000 click=$B wait=9000 $(play 8) >> "$O/p1.log" 2>&1; wait $A
python3 - "$O" "${ANSWER:-yes}" <<'P'
import re,sys
a,b=(open(f'{sys.argv[1]}/p{i}.log',errors='replace').read() for i in (0,1)); after=b.split('RESTARTED')[1]
c=[dict(re.findall(r'NET frame=(\d+) crc=(\w+)',x)) for x in (a,after)]; s=set(c[0])&set(c[1]); d=[f for f in s if c[0][f]!=c[1][f]]
moves=a.count('ORDER 1 MSG_DO_MOVETO'); before=b.split('RESTARTED')[0].count('ORDER 1 MSG_DO_MOVETO'); left='LEFT seat=1' in a
print(f'shared checks after the restart {len(s)}, different {len(d)}, moves of the returning player {before} before, {moves-before} after, seen leaving by the other: {left}')
print('PASS' if (len(s)>10 and not d and moves-before>5 and 'back in seat 1' in after if sys.argv[2]=='yes' else left and not c[1]) else 'FAILED')
P

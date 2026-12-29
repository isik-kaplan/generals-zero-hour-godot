#!/bin/bash
# Three copies of the game on this Mac meet through a server; the third freezes for 15 seconds in the middle and must catch up. No window, no sound.
cd "$HOME/zh-engine"; export AGENT=${AGENT:-net}; T=${1:-75}; PORT=$((20000 + $$ % 20000)); export ZHE_NET_LOG=1 ZHE_SERVER=127.0.0.1:$PORT
agents/${AGENT:-net}/server $PORT > out/server.log 2>&1 & S=$!; trap 'kill $S 2>/dev/null' EXIT; sleep 1
M="move=500,300 wait=300 move=520,310 wait=2500 click=1286,261 wait=1500 click=1286,261 wait=3000"
play(){ for ((i=0;i<$1/3;i++)); do echo -n "drag=150,60,1450,600 wait=500 click=$((400+RANDOM%800)),$((100+RANDOM%450)) wait=2300 "; done; }
P=(); names=(srv0 srv1 srv2)
for i in 0 1 2; do mkdir -p out/app-user-srv$i; echo "UserName = p_00$((i+1))_00" > out/app-user-srv$i/Network.ini; done
printf 'Map = maps_2Ftwilight_20flame_2Ftwilight_20flame_2Emap\n' >> out/app-user-srv0/Network.ini
bash app-test.sh srv0 $((T+80)) $M click=278,787 wait=22000 click=328,801 wait=12000 $(play $T) & P+=($!)
for i in 1 2; do bash app-test.sh srv$i $((T+80)) $M wait=$((4000+i*2500)) click=790,212 wait=500 click=626,787 wait=3000 click=328,801 wait=$((22000-i*2500)) $(play $T) & P+=($!); done
sleep 62; V=$(pgrep -f 'app_test .*app-user-srv2/'); echo "freezing $V at $(grep -a '^NET' out/srv2.log | tail -1)"; kill -STOP $V; sleep 15; kill -CONT $V; sleep 6; for i in 0 1 2; do echo "6 s later, player $i: $(grep -a '^NET' out/srv$i.log | tail -1)"; done
wait "${P[@]}"
python3 - <<'P2'
import re
r=[dict(re.findall(r'NET frame=(\d+) crc=(\w+)',open(f'out/srv{i}.log',errors='replace').read())) for i in range(3)]
c=set(r[0])&set(r[1])&set(r[2]); bad=[f for f in c if len({x[f] for x in r})>1]
print('checks:',[len(x) for x in r],'shared by all',len(c),'different',len(bad)); F=('out/srv0.log','out/srv1.log','out/srv2.log')
m=[[sum(l.startswith('ORDER %d MSG_DO_MOVETO'%w) for l in open(f,errors='replace')) for w in range(len(F))] for f in F]
kinds=len({r[0][x] for x in c}) if c else 0
print('move orders seen (row: computer, column: who gave them):',m,' different checksums:',kinds)
print('PASS' if (len(c)>10 and not bad) and min(map(min,m))>=5 and kinds>len(c)//2 else 'FAILED')
P2
grep -ahE '^ZHE|^LEFT' out/srv?.log | head; cat out/server.log

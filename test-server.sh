#!/bin/bash
# Two copies of the game on this Mac meet through a server by clicking through the real menus. No window, no sound.
# usage: test-server.sh [seconds of play]    HOSTLEAVES=1: the host closes the game halfway, the other must play on
cd "$HOME/zh-engine"; export AGENT=${AGENT:-net}; T=${1:-40}; PORT=$((20000 + $$ % 20000)); export ZHE_NET_LOG=1 ZHE_SERVER=127.0.0.1:$PORT
if [ -n "$LINUX" ]; then # the server in a Linux container, image from net/Dockerfile
  C=$(docker run -d --rm -e -p 127.0.0.1:$PORT:8089/udp coldwake-server) || exit 1; trap 'docker logs $C > out/server.log 2>&1; cat out/server.log; docker stop -t 1 $C > /dev/null' EXIT; : > out/server.log
else agents/${AGENT:-net}/server $PORT > out/server.log 2>&1 & S=$!; trap 'kill $S 2>/dev/null' EXIT; fi; sleep 1
M="move=500,300 wait=300 move=520,310 wait=2500 click=1286,261 wait=1500 click=1286,261 wait=3000"
play(){ for ((i=0;i<$1/3;i++)); do echo -n "drag=150,60,1450,600 wait=500 click=$((400+RANDOM%800)),$((100+RANDOM%450)) wait=2300 "; done; }
mkdir -p out/app-user-srvguest; echo "UserName = g_00u_00e_00s_00t_00" > out/app-user-srvguest/Network.ini # two people with one name are refused
HOST=$(play $T); [ -n "$HOSTLEAVES" ] && HOST="$(play $((T/2))) kill"
bash app-test.sh srvhost $((T+75)) $M click=278,787 wait=16000 click=328,801 wait=12000 $HOST & G1=$!
bash app-test.sh srvguest $((T+75)) $M wait=6000 dump click=790,212 wait=500 click=626,787 wait=3000 click=328,801 wait=16000 $(play $T) & G2=$!; wait $G1 $G2
python3 - <<'P'
import re
r=[dict(re.findall(r'NET frame=(\d+) crc=(\w+)',open(f'out/{f}.log').read())) for f in ('srvhost','srvguest')]
c=set(r[0])&set(r[1]); bad=[f for f in c if r[0][f]!=r[1][f]]
print('checks: host',len(r[0]),'guest',len(r[1]),'shared',len(c),'different',len(bad)); F=('out/srvhost.log','out/srvguest.log')
m=[[sum(l.startswith('ORDER %d MSG_DO_MOVETO'%w) for l in open(f,errors='replace')) for w in range(len(F))] for f in F]
kinds=len({r[0][x] for x in c}) if c else 0
print('move orders seen (row: computer, column: who gave them):',m,' different checksums:',kinds)
print('PASS' if (c and not bad) and min(map(min,m))>=5 and kinds>len(c)//2 else 'FAILED')
P
grep -hE '^ZHE|^LEFT' out/srvhost.log out/srvguest.log | head; cat out/server.log

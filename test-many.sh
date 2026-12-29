#!/bin/bash
# An online match of 2 to 8 real games on this Mac, each with its own trouble. No window, no sound. The first player's program carries the match.
# usage: test-many.sh <people> <seconds> [name=value...]   for example: loss=1 burst=2 far=3 slow=4 gone=5 quit=6 crash=7 hostquit=1
#   loss, burst, far, gone, both: the connection of that player (20% loss; 150 ms bursts; 250 ms there and back; nothing for 30 s; 150 ms with 10%)
#   desync: from step 900 on its game is not the same any more, the others go on without it   stuck: never finishes loading (start after 90 s)
#   rules: a build with other rules; it is refused with a message, the others play without it
#   slow: 40 ms for every step of 16.7 for ten seconds   quit: leaves halfway   crash: is killed and started again   hostquit: the host leaves halfway
#   ai=<computer players>   map=<path>   NEEDS: at least 6 moves of each player seen by all, changing and equal checksums, few stops for the players without trouble
Z="$HOME/zh-engine"; cd "$Z"; H=$1; T=$2; shift 2; AI=0; MAP='Maps\Twilight Flame\Twilight Flame.map'
loss=-1; burst=-1; far=-1; slow=-1; gone=-1; both=-1; quit=-1; crash=-1; desync=-1; stuck=-1; rules=-1; hostquit=0; for a in "$@"; do case $a in ai=*) AI=${a#*=};; map=*) MAP=${a#*=};; *) eval "$a";; esac; done
B="$Z/agents/${AGENT:-net}"; OUT="$Z/out/net-many-$(date +%H%M%S)"; mkdir -p "$OUT"; PORT=${PORT:-$((20000 + $$ % 20000))}; SEED=$RANDOM; export ZHE_NET_LOG=1
spec(){ case $1 in $loss) echo 20:40:10:0:0:0:0;; $burst) echo 0:10:10:7:150:0:0;; $far) echo 2:125:15:0:0:0:0;; $gone) echo 1:25:10:0:0:$((T/3+25)):$((T/3+55));; $both) echo 10:75:40:0:0:0:0;; *) echo 0:3:3:0:0:0:0;; esac; }
S=(); for ((i=1;i<H;i++)); do S+=("$((PORT+i)):$(spec $i)"); done
"$Z/net/badnet" 127.0.0.1 $PORT "${S[@]}" > "$OUT/net.log" & NET=$!; trap 'kill $NET 2>/dev/null' EXIT
play(){ for ((k=0;k<$1*10/14;k++)); do echo -n "drag=150,60,1450,600 wait=200 click=$((400+RANDOM%800)),$((100+RANDOM%450)) wait=1200 "; done; }
game(){ local i=$1; shift; mkdir -p "$OUT/user$i"; local V=$((PORT+i)) W= DES= STUCK= RULES=; [ $i = $rules ] && RULES=9; [ $i = $desync ] && DES=900; [ $i = $stuck ] && STUCK=1; [ $i = 0 ] && V=$PORT; [ $i = $slow ] && W="40,1500,2100"
  env ${RULES:+ZHE_RULES=$RULES} ${DES:+ZHE_DESYNC=$DES} ${STUCK:+ZHE_STUCK=1} ZHE_PORT=$PORT ZHE_VIA=$V ${W:+ZHE_SLOW=$W} ${RET:+ZHE_RETURN=1} "$B/app_test" "$Z/run-full/" "$Z/run-full/ZH_Generals/" "$OUT/user$i/" $LIMIT "$@" >> "$OUT/p$i.log" 2>> "$OUT/p$i.err"; }
P=(); LIMIT=$((T+20))
for ((i=0;i<H;i++)); do ST="wait=2000 $(play $T)"
  [ $i = $quit ] && ST="wait=2000 $(play $((T/2))) leave"; [ $i = 0 ] && [ "$hostquit" = 1 ] && ST="wait=2000 $(play $((T/2))) leave"; [ $i = $crash ] && ST="wait=2000 $(play $((T/2))) kill"
  if [ $i = $crash ]; then ( game $i "lan=$MAP|$i|$H|$AI|$SEED|0" $ST; echo "RESTARTED $(date +%H:%M:%S)" >> "$OUT/p$i.log"; RET=1; LIMIT=$((T/2+5)); game $i wait=500 $(play $((T/2))) ) & else game $i "lan=$MAP|$i|$H|$AI|$SEED|0" $ST & fi; P+=($!); done
wait "${P[@]}"; kill $NET; wait $NET 2>/dev/null
python3 - "$OUT" "$H" "$loss,$burst,$far,$slow,$gone,$both,$quit,$crash,$desync,$stuck,$rules" <<'P2'
import re,sys
out,n=sys.argv[1],int(sys.argv[2]); names=dict(zip(map(int,sys.argv[3].split(',')),['20% loss','bursts','far away','slow PC','30 s without connection','150 ms 10%','quits','crashes','goes wrong','never ready','other build']))
logs=[open(f'{out}/p{i}.log',errors='replace').read() for i in range(n)]
crc=[dict(re.findall(r'NET frame=(\d+) crc=(\w+)',l)) for l in logs]; wrong=[i for i in names if i>=0 and names[i]=='goes wrong']
for i in wrong: crc[i]={f:c for f,c in crc[i].items() if int(f)<900}
frames=sorted(set().union(*crc),key=int); shared=[f for f in frames if sum(f in c for c in crc)>1]; bad=[f for f in shared if len({c[f] for c in crc if f in c})>1]
allof=[f for f in frames if all(f in c for c in crc)]; kinds=len({c[f] for c in crc for f in shared if f in c}); ok=bool(shared) and not bad and kinds>len(shared)//2
print(f'{n} players: {len(shared)} checks shared by two or more, {len(allof)} by all, {len(bad)} different, {kinds} kinds, last step of each: {[max(map(int,c),default=0) for c in crc]}')
for i,l in enumerate(logs):
    s=[dict(re.findall(r'(\w+)=([\d.]+)',x)) for x in l.splitlines() if x.startswith('NETSTAT')]; s=s[1:] or s
    seen=[l.count(f'ORDER {w} MSG_DO_MOVETO') for w in range(n)]
    v=[int(x['half']) for x in s if int(x['orders'])]; stops=sum(int(x['stops']) for x in s); longest=max((int(x['longest']) for x in s),default=0)
    ends=[x for x in l.splitlines() if x.startswith(('LEFT','DIFFERENT','HOSTED','RESTARTED','ZHE network: back'))]
    print(f"  {i} {names.get(i,'good'):24} own orders in {sorted(v)[len(v)//2] if v else '-'} ms, stops {stops}, longest {longest} ms, moves seen {seen}, {s[-1].get('reserve','?') if s else '?'} ms reserve"+('  ' +'; '.join(ends) if ends else ''))
    if min(m for w,m in enumerate(seen) if names.get(w)!='other build')<6 and names.get(i) not in('quits','crashes','goes wrong','never ready','other build'): ok=False; print('     too few orders')
    if i not in names and stops>4: ok=False; print('     a player without trouble had to wait')
for i in names:
    if i>=0 and names[i]=='crashes' and ('back in seat' not in logs[i] or max(map(int,crc[i]),default=0)<0.8*max(max(map(int,c),default=0) for c in crc)): ok=False; print('     player',i,'did not come back')
for i in wrong:
    named=[j for j,l in enumerate(logs) if f'DIFFERENT seat={i}' in l]; print('  named by',named); ok&=len(named)==n-1
for i in names:
    if i>=0 and names[i]=='other build': ok&='refused: this match is played with another build' in open(f'{out}/p{i}.err',errors='replace').read() and not crc[i] and all(f'seat {i} has another build' in open(f'{out}/p{j}.err',errors='replace').read() for j in range(n) if j!=i)
print('PASS' if ok else 'FAILED',out)
P2
grep -h 'ZHE' "$OUT"/p?.err | sort | uniq -c | sort -rn | head -6

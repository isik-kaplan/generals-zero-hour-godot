#!/bin/bash
# Two builds with different rules meet in one lobby (through a server, by clicking through the real menus). No window, no sound.
# usage: test-versions.sh          the guest has other rules than the host: refused, both are told, no match
#        OLDHOST=<app_test>        the host is that older build, which does not compare: the guest has to notice
#        GUEST=2                   the same number as kSimulationRules (control): the guest gets in
cd "$HOME/zh-engine"; A=agents/${AGENT:-net}; O="$PWD/out/net-versions"; rm -rf "$O"; mkdir -p "$O/user0" "$O/user1"; PORT=$((20000 + $$ % 20000))
echo "UserName = g_00u_00e_00s_00t_00" > "$O/user1/Network.ini"
$A/server $PORT > "$O/server.log" 2>&1 & S=$!; trap 'kill $S 2>/dev/null' EXIT; sleep 1
export ZHE_NET_LOG=1 ZHE_SAMEROOM=1 ZHE_SERVER=127.0.0.1:$PORT; M="move=500,300 wait=300 move=520,310 wait=2500 click=1286,261 wait=1500 click=1286,261 wait=3000"
game(){ local b=$1 i=$2; shift 2; "$b" "$PWD/run-full/" "$PWD/run-full/ZH_Generals/" "$O/user$i/" "$@" > "$O/p$i.log" 2> "$O/p$i.err"; }
game "${OLDHOST:-$A/app_test}" 0 50 $M click=278,787 wait=20000 dump & G1=$!
ZHE_RULES=${GUEST:-9999} game $A/app_test 1 50 $M wait=6000 click=790,212 wait=500 click=626,787 wait=4000 dump & G2=$!; wait $G1 $G2
for i in 0 1; do echo "player $i: $(grep -h '^ZHE' "$O/p$i.err" | tr '\n' ' ')"; sed -n '/^frame [0-9]*:/,$p' "$O/p$i.log" | grep -v 'triangles.*0,0 - 1' | grep triangles | tail -12; done

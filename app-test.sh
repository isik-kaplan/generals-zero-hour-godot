#!/bin/bash
# Runs the whole game on the Mac without a window. usage: app-test.sh <name> <seconds> [steps...]  -> out/<name>.log   (DEBUG=1: show the stack of a crash)
R="$HOME/zh-engine"; N=$1; shift; U="$R/out/app-user-$N"; mkdir -p "$U"
A=("$([ -n "$AGENT" ] && echo "$R/agents/$AGENT/app_test" || echo "$R/gx/build/macos-vulkan/Godot/app_test")" "$R/run-full/" "$R/run-full/ZH_Generals/" "$U/" "$@")
if [ -n "$DEBUG" ]; then lldb --batch -o run -k 'bt 30' -k quit -- "${A[@]}" > "$R/out/$N.log" 2>&1; else "${A[@]}" > "$R/out/$N.log" 2>&1; fi
echo "exit $?"

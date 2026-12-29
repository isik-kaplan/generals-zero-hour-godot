#!/bin/bash
# usage: guard.sh <build pid>. Stops that build and everything it started if ~/zh-engine passes 9 GB.
kids() { local c; for c in $(pgrep -P "$1"); do kids "$c"; echo "$c"; done; }
cd "$HOME/zh-engine" || exit 1
while kill -0 "$1" 2>/dev/null; do
  k=$(du -sk . 2>/dev/null | cut -f1)
  if [ "${k:-0}" -gt 9437184 ]; then all="$1 $(kids "$1")"; kill -TERM $all; echo "STOPPED build at $((k/1024)) MB"; exit 2; fi
  sleep 10
done
echo "build ended, folder at $(du -sh . | cut -f1)"

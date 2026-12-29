#!/bin/bash
# Windows that close themselves during a mouse event must not be used again (it crashed once). A few seconds, no window, no sound.
cd "$HOME/zh-engine"; mkdir -p out/app-user-windows
ZHE_CHECK="until=menu wait=500 closing quit" perl -e 'alarm 50; exec @ARGV' agents/${AGENT:-lead}/app_test "$PWD/run-full/" "$PWD/run-full/ZH_Generals/" "$PWD/out/app-user-windows/" 45 > out/test-windows.log 2>&1
grep -a '^CHECK' out/test-windows.log; [ "$(grep -ac '^CHECK closing.*ok$' out/test-windows.log)" = 2 ] && echo PASS || { echo FAILED; exit 1; }

#!/bin/bash
# Builds on the Mac and shows only the errors.
bash "$HOME/zh-engine/build-mac.sh" > "$HOME/zh-engine/out/build.log" 2>&1; grep -E ' error: |BUILD-OK|FAILED:|Undefined|"_.*referenced|ld: ' "$HOME/zh-engine/out/build.log" | sort -u | head -${1:-25}

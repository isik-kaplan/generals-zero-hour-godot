#!/bin/bash
# Coldwake on the Mac, with a window and sound. Double-click it, or run it in a terminal.
cd "$HOME/zh-engine" && exec /Applications/Godot.app/Contents/MacOS/Godot --path "$HOME/zh-engine/godot" -- game="$HOME/zh-engine/run-play"

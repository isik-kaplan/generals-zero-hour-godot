#!/bin/bash
# Exports the game to dist/ with every library it needs inside. usage: ci/package-unix.sh <godot program>
set -eo pipefail
R=$PWD; G=$1; mkdir -p dist godot/bin
if [ "$(uname)" = Darwin ]; then
  cp gx/build/macos-vulkan/Godot/libzhe_godot.dylib godot/bin/
  # Godot crashes the first time it runs on a computer, after it has made its settings; the second time it works.
  "$G" --headless --path godot --import || "$G" --headless --path godot --import; "$G" --headless --path godot --export-release macOS "$R/dist/Coldwake.app"
  A=dist/Coldwake.app; L=$(find $A -name 'libzhe_godot*' -type f | head -1); [ -n "$L" ] || { echo "the library is not in the app"; exit 1; }
  D=$(dirname "$L")
  # Our library is for Apple processors only.
  P=$A/Contents/MacOS/Coldwake; lipo "$P" -thin arm64 -output "$P.thin"; mv "$P.thin" "$P"; chmod +x "$P"
  # The libraries it loads that are not part of macOS, and theirs, go beside it.
  todo=("$L")
  while [ ${#todo[@]} -gt 0 ]; do
    f=${todo[0]}; todo=("${todo[@]:1}")
    for d in $(otool -L "$f" | tail -n +2 | awk '{print $1}' | grep -vE '^(/usr/lib|/System)/' || true); do
      n=$(basename "$d"); [ "$n" = "$(basename "$f")" ] && continue
      if [ ! -f "$D/$n" ]; then s=$d; [ -f "$s" ] || s=$(find gx/build/macos-vulkan -name "$n" | head -1); [ -n "$s" ] || { echo "$n is missing"; exit 1; }; cp -L "$s" "$D/$n"; chmod u+w "$D/$n"; todo+=("$D/$n"); fi
      install_name_tool -change "$d" "@loader_path/$n" "$f"
    done
  done
  cp gx/LICENSE.md godot/NOTICE.txt godot/Coldwake.bar $A/Contents/Resources/
  for f in "$D"/*.dylib; do install_name_tool -id "@loader_path/$(basename "$f")" "$f"; done # a library's own name counts as a link too
  find "$D" -type f \( -name '*.dylib' -o -name 'libzhe_godot*' \) -exec codesign --force -s - {} \;
  codesign --force --deep -s - $A; codesign --verify --deep $A
  if otool -L "$D"/* 2>/dev/null | grep -E '/opt/homebrew|/usr/local|/Users/'; then echo "a library still points outside the app"; exit 1; fi
  ditto -c -k --keepParent $A dist/Coldwake-macos.zip # updates use this one
  # The disk image for people: the app beside a link to the Applications folder.
  mkdir -p dist/image; ditto $A dist/image/Coldwake.app; ln -s /Applications dist/image/Applications
  for i in 1 2 3; do hdiutil create -volname Coldwake -srcfolder dist/image -format UDZO -ov dist/Coldwake-macos.dmg && break; [ $i != 3 ] || exit 1; sleep 10; done # sometimes "busy" on GitHub's computers
  rm -r dist/image
else
  O=dist/Coldwake; mkdir -p $O; cp gx/build/linux64-deploy/Godot/libzhe_godot.so godot/bin/
  # Godot crashes the first time it runs on a computer, after it has made its settings; the second time it works.
  "$G" --headless --path godot --import || "$G" --headless --path godot --import; "$G" --headless --path godot --export-release Linux "$R/$O/Coldwake.x86_64"
  [ -f $O/libzhe_godot.so ] || cp godot/bin/libzhe_godot.so $O/
  # What was built here goes along; the system's own libraries do not.
  ldd $O/libzhe_godot.so; for s in $(ldd $O/libzhe_godot.so | awk '/=> .*gx\/build/ {print $3}'); do cp -L "$s" $O/; done
  for f in $O/*.so*; do strip --strip-unneeded "$f"; patchelf --set-rpath '$ORIGIN' "$f"; done
  if ldd $O/libzhe_godot.so | grep 'not found'; then exit 1; fi
  cp gx/LICENSE.md godot/NOTICE.txt godot/Coldwake.bar $O/; cp ci/linux-install.sh $O/install.sh
  (cd $O; { ls; echo files.txt; } > ../files.txt; mv ../files.txt .) # updates replace the folder only when nothing else is in it (godot/updater.gd)
  tar -C dist -czf dist/Coldwake-linux.tar.gz Coldwake
fi
du -sh dist/*

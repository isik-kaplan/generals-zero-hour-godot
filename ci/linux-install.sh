#!/bin/sh
# Installs Coldwake for this user, without root: ~/.local/opt/coldwake, an entry in the menu, and coldwake:// links.
# usage: ./install.sh           from the unpacked folder
#        ./install.sh remove    takes it away again; settings, replays and maps stay in ~/.local/share/Coldwake
set -e
NAME=${COLDWAKE_NAME:-coldwake} # tests use another name
DATA=${XDG_DATA_HOME:-$HOME/.local/share}; TO=$HOME/.local/opt/$NAME; ENTRY=$DATA/applications/$NAME.desktop
tell_desktop() { if command -v update-desktop-database >/dev/null; then update-desktop-database "$DATA/applications" || true; fi; }
if [ "$1" = remove ]; then
	rm -rf "$TO/game" "$TO/Coldwake-update"; rm -f "$ENTRY" "$DATA/applications/$NAME-link.desktop"; rmdir "$TO" 2>/dev/null || true; tell_desktop
	echo "Coldwake is removed. Your settings, replays and maps are still in $DATA/Coldwake"; exit
fi
FROM=$(cd "$(dirname "$0")" && pwd)
[ "$FROM" != "$TO/game" ] || { echo "Coldwake is installed already"; exit 1; }
mkdir -p "$TO" "$DATA/applications"; rm -rf "$TO/game" "$TO/Coldwake-update"; cp -R "$FROM" "$TO/game"
cat > "$ENTRY" <<END
[Desktop Entry]
Type=Application
Name=Coldwake
Comment=Zero Hour with your own game files
Exec="$TO/game/Coldwake.x86_64"
Terminal=false
Categories=Game;StrategyGame;
END
# Links go to an entry of their own: it only hands them over and shows nothing itself.
cat > "$DATA/applications/$NAME-link.desktop" <<END
[Desktop Entry]
Type=Application
Name=Coldwake link
Exec="$TO/game/Coldwake.x86_64" --headless -- link %u
Terminal=false
NoDisplay=true
MimeType=x-scheme-handler/$NAME;
END
tell_desktop
if command -v xdg-mime >/dev/null; then xdg-mime default "$NAME-link.desktop" "x-scheme-handler/$NAME" || true; fi
echo "Coldwake is installed. Start it from the menu, or with $TO/game/Coldwake.x86_64"

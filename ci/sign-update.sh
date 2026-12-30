#!/bin/bash
# Makes the signed list that the update button in the game believes. Run on the lead's Mac after the release is published and tested:
#   ci/sign-update.sh 0.4.0 notes.txt        -> "$D/dist/Coldwake-update.txt", and the command that adds it to the release
# Until that file is in the release, nobody's game offers the update. Sizes and checksums come from the release at GitHub,
# or from a folder with the files: ci/sign-update.sh 0.4.0 notes.txt <folder>
# The private key is only in the Mac's Keychain (service coldwake-update-key, the DER form in base64), and never in a file or in a command line.
set -eo pipefail
V=$1; N=$2; F=$3; R=isik-kaplan/generals-zero-hour-godot; D=$(cd "$(dirname "$0")/.." && pwd)
[[ $V =~ ^[0-9]+\.[0-9]+\.[0-9]+$ && -f $N ]] || { echo "usage: ci/sign-update.sh <version> <file with the notes> [folder]"; exit 1; }
if [ -n "$F" ]; then L=$(cd "$F"; for f in Coldwake-windows.zip Coldwake-macos.zip Coldwake-linux.tar.gz; do [ ! -f $f ] || echo "$f $(stat -f %z $f) $(shasum -a 256 $f | cut -d' ' -f1)"; done)
else L=$(gh release view "v$V" -R $R --json assets -q '.assets[]|"\(.name) \(.size) \(.digest)"' | sed 's/sha256://'); fi
mkdir -p "$D/dist"; T=$(python3 - "$V" "$N" "$L" <<'P'
import json, sys
system = {"Coldwake-windows.zip": "windows", "Coldwake-macos.zip": "macos", "Coldwake-linux.tar.gz": "linux"}
files = {system[n]: {"name": n, "size": int(s), "sha256": h} for n, s, h in (l.split() for l in sys.argv[3].splitlines()) if n in system}
assert "windows" in files, "no Windows package"
assert all(len(f["sha256"]) == 64 for f in files.values()), "a checksum is missing"
print(json.dumps({"program": "Coldwake", "version": sys.argv[1], "notes": open(sys.argv[2]).read().strip()[:1500], "files": files}))
P
)
key() { security find-generic-password -s "${COLDWAKE_KEY:-coldwake-update-key}" -w ${COLDWAKE_KEYCHAIN:+"$COLDWAKE_KEYCHAIN"} | base64 -D | openssl rsa -inform DER 2>/dev/null; }
S=$(printf '%s' "$T" | openssl dgst -sha256 -sign <(key) | base64 | tr -d '\n'); [ ${#S} -gt 300 ] || { echo "the key is not in the Keychain, or was refused"; exit 1; }
printf '%s\n%s' "$S" "$T" > "$D/dist/Coldwake-update.txt"
# Checked with the public key that the game holds: a list that no game would accept must not go out.
sed -n '/^const KEY := /s/^const KEY := "\(.*\)".*/\1/p' "$D/godot/updater.gd" | sed 's/\\n/\
/g' > "$D/dist/public.pem"
printf '%s' "$T" | openssl dgst -sha256 -verify "$D/dist/public.pem" -signature <(printf '%s' "$S" | base64 -D) || { echo "the key in godot/updater.gd does not fit"; rm "$D/dist/Coldwake-update.txt"; exit 1; }
rm "$D/dist/public.pem"; echo "$T"; echo; echo "gh release upload v$V $D/dist/Coldwake-update.txt -R $R"

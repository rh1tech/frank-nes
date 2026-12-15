#!/bin/bash
# frank-nes — release images for every board: ./release.sh [A.BB]
# Output: release/<board>_frank-nes_A_BB.uf2 (console on the UART: the native USB is the host)
# and release/sdcard_A_BB.zip: sdcard/ with metadata.bin made from the ScreenScraper
# download in $FRANK_NES_METADATA (tools/mkmeta.py; descr/ and images/160/ inside)
# SPDX-License-Identifier: GPL-3.0-or-later
set -e
cd "$(dirname "$0")"
[ -n "$1" ] && echo "$1" > version.txt
V=$(tr -d '[:space:]' < version.txt); V=${V//./_}
mkdir -p release
for b in M2 M1 Z0 PC NA NB FZ FN OL AF; do
    ./build.sh "$b" -clean -uart >/dev/null
    l=$(echo "$b" | tr A-Z a-z)
    cp "build-$l/${l}_frank-nes.uf2" "release/${l}_frank-nes_$V.uf2"
    echo "release/${l}_frank-nes_$V.uf2"
done

# the card: sdcard/ as it is in git, and metadata.bin made now (not kept in git)
META=${FRANK_NES_METADATA:-/Volumes/1TB/Documents/FRANK/nes/metadata}
[ -d "$META" ] || { echo "no ScreenScraper metadata in $META (set FRANK_NES_METADATA)" >&2; exit 1; }
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
cp -R sdcard/ "$T/"
find "$T" -name .gitkeep -delete
python3 tools/mkmeta.py "$META" "$T/nes/metadata.bin"
rm -f "release/sdcard_$V.zip"
(cd "$T" && zip -qr -X "$OLDPWD/release/sdcard_$V.zip" README.md nes)
echo "release/sdcard_$V.zip"

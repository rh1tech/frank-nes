#!/bin/bash
# frank-nes — release images, every board and video output: ./release.sh [A.BB]
# Output: release/<board>_frank-nes_<output>_A_BB.uf2 for tools/release_matrix.sh's
# variants (console on the UART: the native USB is the host)
# and release/sdcard_A_BB.zip: sdcard/, without box art (the covers are their owners'); for
# a card of your own, $FRANK_NES_METADATA is a ScreenScraper download (tools/mkmeta.py; descr/ and images/160/ inside)
# JOBS=N: variants built at a time (default 4, three compilers each)
# SPDX-License-Identifier: GPL-3.0-or-later
set -e
cd "$(dirname "$0")"
source tools/release_matrix.sh
[ -n "$1" ] && echo "$1" > version.txt
V=$(tr -d '[:space:]' < version.txt); V=${V//./_}
mkdir -p release
export V CMAKE_BUILD_PARALLEL_LEVEL=${CMAKE_BUILD_PARALLEL_LEVEL:-3}
one() {   # BOARD OUTPUT: its own empty build directory, its log beside the image
    l=$(echo "$1" | tr A-Z a-z)
    b=build-$l; [ "$2" = hdmi ] || b=$b-$2
    log=release/build_${l}_$2.log
    ./build.sh "$1" "$2" -clean -uart > "$log" 2>&1 || { echo "FAILED $1 $2: $log" >&2; return 1; }
    cp "$b/${l}_frank-nes.uf2" "release/${l}_frank-nes_$2_$V.uf2"
    rm "$log"
    echo "release/${l}_frank-nes_$2_$V.uf2"
}
export -f one
printf '%s\n' "${VARIANTS[@]}" | xargs -P "${JOBS:-4}" -L1 bash -c 'one "$@"' _

# the card: sdcard/ as it is in git, and metadata.bin when a download is given
META=${FRANK_NES_METADATA:-}
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
cp -R sdcard/ "$T/"
find "$T" -name .gitkeep -delete
[ -z "$META" ] || python3 tools/mkmeta.py "$META" "$T/nes/metadata.bin"   # not for a release
rm -f "release/sdcard_$V.zip"
(cd "$T" && zip -qr -X "$OLDPWD/release/sdcard_$V.zip" README.md nes)
echo "release/sdcard_$V.zip"

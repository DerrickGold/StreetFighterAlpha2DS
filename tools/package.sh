#!/bin/sh
# Package the checked link with just the records named by this generation.
set -eu
cd "$(dirname "$0")/.."
export SNESDS_ROOT=${SNESDS_ROOT:-$PWD/../snesrecomp-nds}
export SNESDS_RUNTIME=$PWD/build/runtime
export SNESDS_STOCK_RAM=1 SNESDS_ROM_PAGING=1 SNESDS_ROM_SHADOW=0
. "$SNESDS_ROOT/tools/env.sh"
assets=$(mktemp -d build/assets.XXXXXXXX)
trap 'rm -rf "$assets"' EXIT
record=$(sed -n 's/^#define SNESDS_PACKED_IR_FILE "nitro:\/\(ir-[a-f0-9]*\.bin\)"$/\1/p' build/gen/compact_v2.h)
test -f "build/assets/$record"
cp "build/assets/$record" "$assets/"
package() {
    SNESDS_BANNER_TITLE="Street Fighter Alpha 2;DS demo v0.1.0" \
        sh "$SNESDS_ROOT/tools/pack_cartridge.sh" "build/$1.nds" \
        build/game/game.elf build/arm7-stock/arm7.elf "$assets"
}
package game/StreetFighterAlpha2DS
# Only the explicit private emulator test gets an embedded ROM. The
# stock runner has no writable flashcart, so emulate an already primed
# card in its temporary NitroFS. Never stage these files for distribution.
if [ "${EMBED_ROM:-0}" = 1 ]; then
    mkdir -p build/private
    if [ "${SFA_TEST_PACK:-1}" = 1 ]; then
        cc -std=c11 -O2 -Iport tests/pack.c chip/pack.c chip/cache.c chip/sdd1.c chip/poses.c -o build/private/make-pack
        build/private/make-pack sfa2.sfc "$assets/sfa2.bin" "$assets/poses.bin"
    fi
    cp sfa2.sfc "$assets/rom.sfc"
    package private/test
fi

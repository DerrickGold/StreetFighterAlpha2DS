#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
root=$PWD
nds_src=${SNESDS_ROOT:-$root/../snesrecomp-nds}
export SNESDS_ROOT=$root/build/ds-adapter
# SFA_BASELINE keeps the mapper, scheduler, graphics caches and audio
# driver fixed. Measure shared code without private performance patches.
export SFA_BASELINE=${SFA_BASELINE:-0}
# For a compiler comparison, keep the playable build's cache, audio,
# video and placement settings while turning off all three gameplay hooks.
if [ "$SFA_BASELINE" = 1 ] || [ "${SFA_GENERIC_IR:-0}" = 1 ]; then
    export SFA_SCALAR_COMMANDS=1 SFA_SCALAR_SPRITES=1 SFA_SCALAR_FRAME=1
fi
if [ "${1:-}" != --relink ]; then
    mkdir -p "$SNESDS_ROOT"
    cp -R "$nds_src"/arm7 "$nds_src"/arm9 "$nds_src"/include "$nds_src"/tools \
        "$nds_src"/cmd "$nds_src"/armelf "$nds_src"/go.mod "$nds_src"/*.txt "$SNESDS_ROOT/"
    # Retain the private experiments only for the original pinned adapter.
    if [ "$SFA_BASELINE" != 1 ] && ! grep -q upload-polls "$SNESDS_ROOT/tools/env.sh"; then
        (cd "$SNESDS_ROOT" && patch -s -p1 < "$root/tools/audio-nds.patch" &&
            patch -s -p1 < "$root/tools/video-rows.patch")
    fi
    # Older checkouts predate the shared cache budgets and loading callbacks.
    if ! grep -q SNESDS_ROM_PRIMARY_BYTES "$SNESDS_ROOT/arm9/rom_shadow.c"; then
        (cd "$SNESDS_ROOT" && patch -s -p1 < "$root/tools/pose-storage.patch")
    fi
    if ! grep -q SNESDS_HAS_LOADING_CALLBACKS "$SNESDS_ROOT/include/snesds.h"; then
        (cd "$SNESDS_ROOT" && patch -s -p1 < "$root/tools/loading.patch")
    fi
fi
export SNESRECOMP_GO=${SNESRECOMP_GO:-$root/../snesrecomp-go}
export SNESDS_RUNTIME=$root/build/runtime
export SNESDS_STOCK_RAM=1 SNESDS_ROM_PAGING=1 SNESDS_ROM_SHADOW=0 SNESDS_SPC_BATCHING=upload
legacy_polls=
if [ "${SFA_SCALAR_POLLS:-0}" != 1 ]; then
    if grep -q upload-polls "$SNESDS_ROOT/tools/env.sh"; then
        export SNESDS_SPC_BATCHING=upload-polls
    elif [ "$SFA_BASELINE" != 1 ]; then
        legacy_polls=-DSNESDS_BATCH_APU_POLLS=1
    fi
fi
. "$SNESDS_ROOT/tools/env.sh"
test "$(shasum -a 256 sfa2.sfc | cut -d' ' -f1)" = 910a29f834199c63c22beddc749baba746da9922196a553255deade59f4fc127 || { echo "Expected the US sfa2.sfc without copier header"; exit 1; }
if [ "${1:-}" != --relink ]; then
    mkdir -p build/runtime build/assets
    cp -R "$SNESRECOMP_GO/runtime/" build/runtime/
    (cd build && patch -s -p1 <../tools/runtime.patch)
    if ! grep -q SR_PPU_SCANOUT_IRQ_HDMA build/runtime/include/snesrecomp/runner/ppu.h; then
        (cd build && patch -s -p1 <../tools/legacy-hdma.patch)
    fi
    if [ "$SFA_BASELINE" != 1 ] && ! grep -q poll_changed build/runtime/include/snesrecomp/platform_hooks.h; then
        (cd build && patch -s -p1 <../tools/audio-runtime.patch)
    fi
    sh tools/regen.sh
    sh "$SNESDS_ROOT/tools/snesds" pack-ir build/gen build/assets
    python3 tools/tasks.py
    if [ "${SFA_SCALAR_SPRITES:-0}" != 1 ]; then python3 tools/sprites.py; fi
    if [ "${SFA_SCALAR_COMMANDS:-0}" != 1 ]; then python3 tools/commands.py; fi
    if [ "${SFA_SCALAR_FRAME:-0}" != 1 ]; then python3 tools/frame.py; fi
fi
export SNESDS_ARM7_CFLAGS="$legacy_polls -DSNESDS_STOCK_PACKED_IR=1 -DSNESDS_ARM7_IPL_HANDSHAKE=2"
if [ "$SFA_BASELINE" != 1 ] && [ "${SFA_LIVE_BURST:-1}" = 1 ] &&
    grep -q SNESDS_ARM7_LIVE_BURST "$SNESDS_ROOT/arm7/spc7.c"; then
    export SNESDS_ARM7_CFLAGS="$SNESDS_ARM7_CFLAGS -DSNESDS_ARM7_LIVE_BURST=1"
fi
export SNESDS_LDFLAGS="-Wl,--defsym=snesds_stock_packed_ir=1"
export SNESDS_RUNTIME_DEFS="$SNESDS_RUNTIME_DEFS $legacy_polls -DSNESDS_ROM_PAGING=1 -DSNESRECOMP_ROM_PAGING=1 -DSNESRECOMP_COMPACT_SHIPPING=1 -DSNESDS_STOCK_PACKED_IR=1 -DSNESRECOMP_BLOCK_TRACE_MODE=SNESRECOMP_BLOCK_TRACE_LATEST"
# Share the same boundary between the ROM pager and the pose allocator.
export SNESDS_RUNTIME_DEFS="$SNESDS_RUNTIME_DEFS -DSNESDS_ROM_PRIMARY_BYTES=73728 -DSNESDS_ROM_SECONDARY_BYTES=0"
make -f port/core.mk -j8
sh "$SNESDS_ROOT/tools/build_arm7.sh"
export SNESDS_PORT_DIR=port SNESDS_PORT_DEFS="" SNESDS_CORE_LIB=build/core/libcore.a
if [ "${SFA_PACKET_REFERENCE:-0}" = 1 ]; then
    export SNESDS_PORT_DEFS=-DSFA_PACKET_REFERENCE=1
fi
export SNESDS_PORT_INC='-Ibuild -Ibuild/gen'
# Resident ARM9 routines use the existing adapter placement tool.
export SNESDS_ITCM_LIST="$SNESDS_ROOT/itcm_runtime.txt,$SNESDS_ROOT/itcm_compact.txt"
if [ "$SFA_BASELINE" != 1 ]; then
    export SNESDS_ITCM_LIST="$SNESDS_ITCM_LIST,port/itcm.txt"
fi
# Borrow palette scratch only on adapters with explicit ownership handoff.
if [ "$SFA_BASELINE" != 1 ] && [ "${SFA_STORAGE_GUARD:-1}" = 1 ] &&
    grep -q SnesDs_RomRasterStorage "$SNESDS_ROOT/arm9/rom_shadow.h"; then
    export SNESDS_CFLAGS="${SNESDS_CFLAGS:-} -DSNESDS_RASTER_ROM_BYTES=98304 -DSNESDS_REPEAT_TILED_RASTER=1 -DSNESDS_VIDEO_SPARSE_UPDATES=1 -DSNESDS_APU_STAGE_WORDS=4104"
    if [ "${SFA_LOCAL_RASTER:-1}" = 1 ] && [ -f "$SNESDS_ROOT/arm9/video_tiled.inc" ]; then
        export SNESDS_CFLAGS="$SNESDS_CFLAGS -DSNESDS_TILED_RASTER_VRAM=1"
    fi
fi
export SNESDS_CFLAGS="${SNESDS_CFLAGS:-} -DSNESDS_ROM_PAGE_BYTES=2048 -DSNESDS_SCANOUT_ITCM=1"
sh "$SNESDS_ROOT/tools/build_arm9.sh"
sh tools/package.sh

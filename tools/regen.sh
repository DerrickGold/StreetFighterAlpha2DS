#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
root=$PWD
src=${SNESRECOMP_GO:-$root/../snesrecomp-go}
mkdir -p build/compiler build/gen
# A smaller promotion budget can reduce the number of generated C files.
for file in build/gen/*_v2.c; do if [ -f "$file" ]; then rm -f "$file"; fi; done
cp -R "$src/internal" "$src/cmd" "$src/go.mod" build/compiler/
(
    cd build/compiler
    patch -s -p1 < "$root/tools/mapper.patch"
    if [ "${SFA_BASELINE:-0}" != 1 ] && ! grep -q cpu_poll_apu_port_a internal/emitter/poll_wait.go; then
        patch -s -p1 < "$root/tools/audio-compiler.patch"
    fi
    go build -o ../v2regen ./cmd/v2regen
)
# The forced list already covers 10,420 instructions after sharing.
# Give the generic planner room for 14 more without forcing another PC.
set -- -promote-budget 9000
if [ "${SFA_GENERIC_IR:-0}" = 1 ]; then
    set -- -promote-budget 10434 -fpromote-dispatch -fpromote-leaves -fpromote-records
fi
build/v2regen regen --rom "$root/sfa2.sfc" --cfg-dir "$root/recomp" --out-dir "$root/build/gen" --funcs-out "$root/build/funcs.h" --compact-code "$@" -promote-list recomp/promote.txt --experimental-direct-width-demand --allow-stubs --jobs 8 -O2 -fdrop-unreached --host-source "$root/port"

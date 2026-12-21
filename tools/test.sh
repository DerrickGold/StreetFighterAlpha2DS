#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
mkdir -p build/tests
cc -std=c11 -Wall -Wextra -Werror -O2 -Iport tests/handshake.c -o build/tests/handshake
build/tests/handshake
cc -std=c11 -Wall -Wextra -Werror -O2 -Iport tests/vectors.c chip/cache.c chip/sdd1.c chip/pack.c chip/poses.c -o build/tests/vectors
build/tests/vectors
cc -std=c11 -Wall -Wextra -Werror -O2 -Iport tests/compare.c chip/cache.c chip/sdd1.c chip/pack.c chip/poses.c -o build/tests/compare
tmp=$(mktemp -d build/tests/cache.XXXXXXXX)
trap 'rm -rf "$tmp"' EXIT
for test in pack pack_test poses; do
    cc -std=c11 -Wall -Wextra -Werror -O2 -Iport "tests/$test.c" chip/cache.c chip/sdd1.c chip/pack.c chip/poses.c -o "build/tests/$test"
    "build/tests/$test" sfa2.sfc "$tmp/$test.bin"
done
for test in video_updates_test video_blank_test; do
    cc -std=c11 -Wall -Wextra -Werror -O2 "build/ds-adapter/tools/$test.c" -o "build/tests/$test"
    "build/tests/$test"
done
if [ -f build/ds-adapter/tools/video_tiled_test.c ]; then
    for test in video_tiled_test video_updates_test; do
        cc -std=c11 -Wall -Wextra -Werror -O2 -DSNESDS_TILED_RASTER_VRAM=1 \
            "build/ds-adapter/tools/$test.c" -o "build/tests/$test-buffered"
        "build/tests/$test-buffered"
    done
fi
for trace in "$@"; do
    build/tests/compare sfa2.sfc "$trace/dma.txt" "$trace/decoded.dat"
    build/tests/compare sfa2.sfc "$trace/dma.txt" "$trace/decoded.dat" cached
    build/tests/compare sfa2.sfc "$trace/dma.txt" "$trace/decoded.dat" "$tmp/pack.bin"
done
if [ ! -f build/compiler/go.mod ]; then
    echo "Build the cartridge first to prepare the local compiler."
    exit 1
fi
cc -std=c11 -Wall -Wextra -Werror -O2 -Ibuild/runtime/include tests/phase.c -o build/tests/phase
build/tests/phase
cc -std=c11 -Wall -Wextra -Werror -O2 -Ibuild/runtime/include -Ibuild/runtime/src \
    -Ibuild/runtime/src/core -Ibuild/runtime/src/snes -Ibuild/runtime/src/runner \
    tests/fight.c port/sprites.c port/commands.c port/frame.c -o build/tests/fight
build/tests/fight
cp tests/sdd1_test.go build/compiler/internal/rom/
(cd build/compiler && go test ./internal/rom)

python3 tests/registry.py

if [ ! -f build/compiler/internal/ir/apu_poll.go ]; then
    cp tests/audio_poll_test.go build/compiler/internal/emitter/
fi
(cd build/compiler && go test ./internal/emitter -run "TestAccumulatorPortPoll|TestApuPort.*PollEmission|TestIPLStreamPoll")

export SNESDS_RUNTIME=$PWD/build/runtime
sh build/ds-adapter/tools/spc7_ports_test.sh
sh build/ds-adapter/tools/spc7_packets_test.sh

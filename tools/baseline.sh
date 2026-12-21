#!/bin/sh
# Isolate the shared compiler measurements from the playable cartridge.
set -eu
cd "$(dirname "$0")/.."
root=$PWD
export SNESRECOMP_GO=$(cd "${SNESRECOMP_GO:-../snesrecomp-go}" && pwd)
export SNESDS_ROOT=$(cd "${SNESDS_ROOT:-../snesrecomp-nds}" && pwd)
runner=${RUNNER:-$root/../melonDS-bigram/build-core/melonds-stock}
case "$runner" in /*) ;; *) runner=$PWD/$runner ;; esac
test -x "$runner" || { echo "Set RUNNER to the timed stock interpreter" >&2; exit 1; }
test -f sfa2.sfc || { echo "Missing sfa2.sfc" >&2; exit 1; }
mkdir -p build
work=$(mktemp -d "$root/build/baseline.XXXXXXXX")
echo "Private benchmark directory $work"
cp -R chip port tools tests recomp "$work/"
ln -s "$root/sfa2.sfc" "$work/sfa2.sfc"
cd "$work"
SFA_BASELINE=1 EMBED_ROM=1 SFA_TEST_PACK=1 sh tools/build.sh >build.log 2>&1 || { tail -30 build.log >&2; exit 1; }
python3 tests/replays.py
for fighter in ryu adon; do
    set -- --fight-start 3000
    if [ "$fighter" = adon ]; then
        set -- --fight-start 3500 --keys build/replays/grid01.csv
    fi
    frames=6350
    if [ "${SFA_SCALAR_POLLS:-0}" = 1 ] || ! grep -q upload-polls "$SNESDS_ROOT/tools/env.sh"; then
        frames=7600
    fi
    python3 tools/smoke.py --runner "$runner" --profile-fight --check-resident \
        --fighter "$fighter" --frames "$frames" --out "build/$fighter" "$@" >"$fighter.log" 2>&1 ||
        { cat "$fighter.log" >&2; exit 1; }
    cat "$fighter.log"
done

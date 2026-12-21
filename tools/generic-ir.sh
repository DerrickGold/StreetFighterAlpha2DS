#!/bin/sh
# Keep the playable hardware build in place during compiler comparisons.
set -eu
cd "$(dirname "$0")/.."
root=$PWD
export SNESRECOMP_GO=$(cd "${SNESRECOMP_GO:-../snesrecomp-go}" && pwd)
export SNESDS_ROOT=$(cd "${SNESDS_ROOT:-../snesrecomp-nds}" && pwd)
test -f sfa2.sfc || { echo 'Missing sfa2.sfc' >&2; exit 1; }
mkdir -p build
work=$(mktemp -d "$root/build/ir-trial.XXXXXXXX")
echo "Building in $work"
cp -R chip port tools tests recomp "$work/"
ln -s "$root/sfa2.sfc" "$work/sfa2.sfc"
cd "$work"
SFA_BASELINE=0 SFA_GENERIC_IR=1 sh tools/build.sh
mkdir -p "$root/build/generic-ir"
cp build/game/StreetFighterAlpha2DS.nds build/game/fit-final.json "$root/build/generic-ir/"
echo "Generic cartridge in $root/build/generic-ir/"

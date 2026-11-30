#!/usr/bin/env bash
set -euo pipefail
ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
BUILD_ROOT=${BUILD_ROOT:-$ROOT/build}
STDLIB="$BUILD_ROOT/deps/circle-stdlib"
# Same stdlib release as MiniDexed-PHL/submod.sh. Nested revisions are pinned
# by that release (Circle 3bbfd6e..., newlib 523c2e0...). No floating branches.
REV=83efe0b460555910878476fdcdbccbc185c92408
mkdir -p "$BUILD_ROOT/deps"
if [[ ! -d "$STDLIB/.git" ]]; then
    git clone --branch v17.2 --depth 1 https://github.com/smuehlst/circle-stdlib.git "$STDLIB"
fi
[[ $(git -C "$STDLIB" rev-parse HEAD) == "$REV" ]] || {
    echo "Unexpected circle-stdlib revision in $STDLIB" >&2; exit 1;
}
git -C "$STDLIB" submodule update --init --depth 1 libs/circle libs/circle-newlib
git -C "$STDLIB/libs/circle" submodule update --init --depth 1 addon/wlan/hostap

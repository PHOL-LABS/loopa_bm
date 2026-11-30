#!/usr/bin/env bash
# Reproduce CI kernel jobs serially, with a fast Linux build filesystem on WSL.
set -euo pipefail
ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
export BUILD_ROOT=${BUILD_ROOT:-/tmp/loopa-bm-verification}
export BUILD_TYPE=${BUILD_TYPE:-release}
case "$BUILD_TYPE" in release) SUFFIX=;; debug) SUFFIX=-debug;;
    *) echo 'BUILD_TYPE must be release or debug' >&2; exit 1;; esac
mkdir -p "$ROOT/build/verification"
MODELS=("$@")
if (( ${#MODELS[@]} == 0 )); then MODELS=(1 2 3 4 5); fi
for model in "${MODELS[@]}"; do
    echo "Building RPi $model ($BUILD_TYPE); log: build/verification/rpi$model$SUFFIX.log"
    RPI="$model" bash "$ROOT/build.sh" > "$ROOT/build/verification/rpi$model$SUFFIX.log" 2>&1
    mkdir -p "$ROOT/build/rpi$model$SUFFIX"
    if [[ $(realpath "$BUILD_ROOT/rpi$model$SUFFIX") != $(realpath "$ROOT/build/rpi$model$SUFFIX") ]]; then
        cp "$BUILD_ROOT/rpi$model$SUFFIX/"*.img "$ROOT/build/rpi$model$SUFFIX/"
    fi
    if [[ "$model" == 4 ]]; then
        export PATH="${TOOLCHAIN_DIR:-$ROOT/.cache/tools}/arm-gnu-toolchain-13.3.rel1-x86_64-aarch64-none-elf/bin:$PATH"
        make -C "$BUILD_ROOT/deps/circle-stdlib/libs/circle/boot" armstub64 \
            >> "$ROOT/build/verification/rpi$model$SUFFIX.log" 2>&1
        mkdir -p "$ROOT/build/deps/circle-stdlib/libs/circle/boot"
        cp "$BUILD_ROOT/deps/circle-stdlib/libs/circle/boot/armstub8-rpi4.bin" \
            "$ROOT/build/deps/circle-stdlib/libs/circle/boot/"
    fi
    echo "PASS: RPi $model"
done

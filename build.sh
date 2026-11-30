#!/usr/bin/env bash
set -euo pipefail
ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
export BUILD_ROOT=${BUILD_ROOT:-$ROOT/build}
RPI=${RPI:-3}
BUILD_TYPE=${BUILD_TYPE:-release}
case "$BUILD_TYPE" in release) SUFFIX=;; debug) SUFFIX=-debug;;
    *) echo 'BUILD_TYPE must be release or debug' >&2; exit 1;; esac
case "$RPI" in 1|2) PREFIX=${TOOLCHAIN_PREFIX:-arm-none-eabi-};;
    3|4|5) PREFIX=${TOOLCHAIN_PREFIX:-aarch64-none-elf-};;
    *) echo 'RPI must be 1, 2, 3, 4 or 5' >&2; exit 1;; esac
TOOLCHAIN_DIR=${TOOLCHAIN_DIR:-$ROOT/.cache/tools}
if [[ "$PREFIX" == aarch64-none-elf- ]]; then
    export PATH="$TOOLCHAIN_DIR/arm-gnu-toolchain-13.3.rel1-x86_64-aarch64-none-elf/bin:$PATH"
elif [[ "$PREFIX" == arm-none-eabi- ]]; then
    export PATH="$TOOLCHAIN_DIR/arm-gnu-toolchain-13.3.rel1-x86_64-arm-none-eabi/bin:$PATH"
fi
command -v "${PREFIX}g++" >/dev/null || { echo "Missing ${PREFIX}g++" >&2; exit 1; }
bash "$ROOT/scripts/bootstrap.sh"
STDLIB="$BUILD_ROOT/deps/circle-stdlib"
JOBS=${JOBS:-$(nproc)}
# Limit parallelism on small build machines.
(( JOBS <= 16 )) || JOBS=16
STAMP="$STDLIB/.loopa-target"
TARGET="$RPI:$PREFIX:addons-v2"
if [[ ! -f "$STAMP" || $(cat "$STAMP") != "$TARGET" ]]; then
    if [[ -f "$STDLIB/Config.mk" ]]; then
        # circle-stdlib's mrproper does not clean these separately-built addons.
        for lib in display Properties; do
            make -C "$STDLIB/libs/circle/addon/$lib" clean
        done
        make -C "$STDLIB" mrproper
    fi
    (cd "$STDLIB" && bash ./configure -r "$RPI" --prefix "$PREFIX" \
        -o SAVE_VFP_REGS_ON_IRQ -o REALTIME -o SCREEN_DMA_BURST_LENGTH=1 \
        -o KERNEL_MAX_SIZE=0x400000)
    printf '%s' "$TARGET" > "$STAMP"
fi
READY="$STDLIB/.loopa-ready"
if (( RPI > 2 )); then NEWLIB_ARCH=aarch64-none-circle; else NEWLIB_ARCH=arm-none-circle; fi
if [[ ! -f "$READY" || $(cat "$READY") != "$TARGET" ||
      ! -f "$STDLIB/install/$NEWLIB_ARCH/lib/libc.a" ||
      ! -f "$STDLIB/libs/circle/lib/libcircle.a" ||
      ! -f "$STDLIB/libs/circle/addon/display/libdisplay.a" ||
      ! -f "$STDLIB/libs/circle/addon/Properties/libproperties.a" ]]; then
    make -C "$STDLIB" -j"$JOBS"
    for lib in display Properties; do
        make -C "$STDLIB/libs/circle/addon/$lib" -j"$JOBS"
    done
    printf '%s' "$TARGET" > "$READY"
fi
# Objects live outside the source tree; each model has a separate directory.
APP="$BUILD_ROOT/rpi$RPI$SUFFIX"
mkdir -p "$APP"
make -C "$APP" -f "$ROOT/baremetal/Makefile" \
    SOURCE_DIR="$ROOT/baremetal" CIRCLE_STDLIB_DIR="$STDLIB" BUILD_TYPE="$BUILD_TYPE" -j"$JOBS"
printf '\nBuilt RPi %s (%s): %s\n' "$RPI" "$BUILD_TYPE" "$APP"

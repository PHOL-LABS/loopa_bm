#!/usr/bin/env bash
set -euo pipefail
ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
case "${1:-64}" in
    64) TARGET=aarch64-none-elf; SHA=7fedf894040580b1db747d06ac5d4263c46e591ffe7695656d1da5accb00a159;;
    32) TARGET=arm-none-eabi; SHA=95c011cee430e64dd6087c75c800f04b9c49832cc1000127a92a97f9c8d83af4;;
    *) echo 'Usage: bash scripts/toolchain.sh 32|64' >&2; exit 1;;
esac
NAME="arm-gnu-toolchain-13.3.rel1-x86_64-$TARGET"
mkdir -p "$ROOT/.cache/tools"
cd "$ROOT/.cache/tools"
if [[ ! -f "$NAME.tar.xz" ]]; then
    curl -fL --retry 3 "https://developer.arm.com/-/media/Files/downloads/gnu/13.3.rel1/binrel/$NAME.tar.xz" -o "$NAME.tar.xz"
fi
printf '%s  %s\n' "$SHA" "$NAME.tar.xz" | sha256sum -c -
if [[ ! -x "$NAME/bin/$TARGET-g++" ]]; then tar -xf "$NAME.tar.xz"; fi
"$ROOT/.cache/tools/$NAME/bin/$TARGET-g++" --version | head -1

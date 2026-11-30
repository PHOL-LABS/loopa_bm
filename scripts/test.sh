#!/usr/bin/env bash
set -euo pipefail
ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
mkdir -p "$ROOT/build/tests"
cd "$ROOT/build/tests"
${CXX:-g++} -std=c++14 -O1 -g -Wall -Wextra -Werror \
    -fsanitize=address,undefined -fno-omit-frame-pointer \
    -I"$ROOT/baremetal" "$ROOT/tests/engine_test.cpp" \
    "$ROOT/baremetal/engine.cpp" "$ROOT/baremetal/storage.cpp" -o engine_test
python3 "$ROOT/scripts/sample_bank.py"
mapfile -t sample_files < <(python3 "$ROOT/scripts/sample_bank.py" --list)
UBSAN_OPTIONS=halt_on_error=1 ASAN_OPTIONS=detect_leaks=1 ./engine_test "${sample_files[@]}"

#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
python3 scripts/generate_logo.py --check

CPP=app/src/main/cpp
IMGUI="$CPP/third_party/imgui"
OUT=build/tests
mkdir -p "$OUT"
CXX="${CXX:-g++}"
FLAGS=(-std=c++17 -O1 -g -Wall -Wextra -fsanitize=undefined
       -fno-sanitize-recover=undefined -D_GLIBCXX_ASSERTIONS -I"$CPP" -I"$IMGUI")

objects=()
for src in "$CPP/ui/ui_core.cpp" "$CPP/ui/ui_widgets.cpp" "$CPP/menu.cpp" \
           "$IMGUI/imgui.cpp" "$IMGUI/imgui_draw.cpp" "$IMGUI/imgui_tables.cpp" "$IMGUI/imgui_widgets.cpp"; do
    obj="$OUT/$(basename "${src%.cpp}").o"
    "$CXX" "${FLAGS[@]}" -c "$src" -o "$obj"
    objects+=("$obj")
done
for test in test fuzz; do
    "$CXX" "${FLAGS[@]}" "tests/$test.cpp" "${objects[@]}" -o "$OUT/$test"
done
python3 tests/run.py

#!/bin/bash
# Збирає модулі Rime SYSui у ~/.config/rime/bin/
set -e
ROOT="$(dirname "$(readlink -f "$0")")"
BIN="$(dirname "$ROOT")/bin"
mkdir -p "$BIN"

declare -A MAP=(
    [topbar]=rime-topbar
    [dock]=rime-dock
    [rime_osd]=rime-osd
)

ARGS=("$@")
[ ${#ARGS[@]} -eq 0 ] && ARGS=(rime_osd)   # topbar/dock — копії mgOS (polling 80 мс, шляхи ~/.config/SYSui): у Rime НЕ збираються за замовчуванням

FLAGS="$(pkg-config --cflags --libs gtk4 gtk4-layer-shell-0 gio-unix-2.0)"
pids=()
for src in "${ARGS[@]}"; do
    out="${MAP[$src]}"
    [ -z "$out" ] && { echo "невідомий модуль Rime: $src"; exit 1; }
    X=""
    [ "$src" = dock ] && X="$(pkg-config --cflags --libs libinput libudev)"
    ( g++ -std=c++17 -O2 -s "$ROOT/src/$src.cpp" -o "$BIN/$out.new" $FLAGS $X && echo "✓ $out" ) &
    pids+=($!)
done

fail=0
for p in "${pids[@]}"; do wait "$p" || fail=1; done
[ $fail -ne 0 ] && { echo "✗ збірка Rime впала"; rm -f "$BIN"/*.new; exit 1; }

for src in "${ARGS[@]}"; do
    out="${MAP[$src]}"
    mv -f "$BIN/$out.new" "$BIN/$out"
done

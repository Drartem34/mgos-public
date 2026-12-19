#!/bin/bash
# sync_rime.sh — копія ~/.config/rime → ~/.local/share/mgos/recovery/rime (без бінарників/state)
# Запускає Claude перед commit (поруч із sync_from_system.sh, який НЕ змінюється).
set -e
SRC="$HOME/.config/rime"
DST="$HOME/.local/share/mgos/recovery/rime"
mkdir -p "$DST/files/hyprland" "$DST/files/bin" "$DST/SYSui/src" "$DST/session"
cp -f "$SRC/settings.json"                "$DST/files/settings.json"
cp -f "$SRC/hyprland/rime.conf"           "$DST/files/hyprland/rime.conf"
cp -f "$SRC/hyprland/touchpad.conf"       "$DST/files/hyprland/touchpad.conf"
cp -f "$SRC/bin/rime-wallpaper.sh"        "$DST/files/bin/rime-wallpaper.sh"
cp -f "$SRC/bin/rime-session"             "$DST/session/rime-session"
cp -f "$SRC/sync_rime.sh"                 "$DST/sync_rime.sh"
cp -f "$SRC"/SYSui/*.sh                   "$DST/SYSui/"
cp -f "$SRC"/SYSui/src/*.cpp "$SRC"/SYSui/src/*.h "$DST/SYSui/src/"
echo "✓ Rime → $DST (бінарники bin/rime-osd|topbar|dock і state/ не копіюються)"

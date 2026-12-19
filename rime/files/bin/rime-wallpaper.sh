#!/usr/bin/env bash
# ============================================================================
#  rime-wallpaper.sh — прості шпалери для сесії mgOS Rime (без відео/pixel_wallpaper)
#  Дозволено запускати лише в активній Rime-сесії (RIME=1 + rime.conf) або з RIME_TEST=1.
# ============================================================================
set -u

if [ "${RIME_TEST:-0}" != "1" ]; then
    if [ "${RIME:-0}" != "1" ] || [ -z "${HYPRLAND_INSTANCE_SIGNATURE:-}" ]; then
        echo "rime-wallpaper: неактивна Rime-сесія (RIME!=1 або немає HYPRLAND_INSTANCE_SIGNATURE)" >&2
        exit 0
    fi
    if ! pgrep -a -x Hyprland 2>/dev/null | grep -q 'rime\.conf'; then
        echo "rime-wallpaper: активний Hyprland не запущено з rime.conf" >&2
        exit 0
    fi
fi

RIME_SETTINGS="$HOME/.config/rime/settings.json"
wp=""

if [ -f "$RIME_SETTINGS" ] && command -v python3 >/dev/null 2>&1; then
    wp=$(python3 -c 'import json,sys; d=json.load(open(sys.argv[1])); print(d.get("wallpaper",""))' "$RIME_SETTINGS" 2>/dev/null || true)
fi

if [ -z "$wp" ] && [ -f "$HOME/.cache/ignis/last_wallpaper.txt" ]; then
    cand=$(head -n 1 "$HOME/.cache/ignis/last_wallpaper.txt" 2>/dev/null || true)
    case "${cand,,}" in
        pixel:*|*.mp4|*.webm|*.gif|*.mkv|*.mov)
            cand=""
            ;;
    esac
    [ -f "$cand" ] && wp="$cand"
fi

if [ -n "$wp" ] && [ -f "$wp" ] && command -v awww >/dev/null 2>&1; then
    pgrep -x awww-daemon >/dev/null 2>&1 || { awww-daemon >/dev/null 2>&1 & }
    for _ in $(seq 30); do
        awww query >/dev/null 2>&1 && break
        sleep 0.1
    done
    awww img "$wp" --resize crop --transition-type none >/dev/null 2>&1 || swaybg -c "#000000" >/dev/null 2>&1 &
else
    swaybg -c "#000000" >/dev/null 2>&1 &
fi

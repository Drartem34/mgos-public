#!/bin/bash
# md5-знімок mgOS/kiosk для перевірки ізоляції Rime: md5_guard.sh <вихідний файл>
out="${1:-/dev/stdout}"
find "$HOME/.config/SYSui" "$HOME/.config/hyprland" "$HOME/.config/hypr" \
     "$HOME/.local/share/mgos/recovery/kiosk" "$HOME/.local/share/mgos/recovery/configs" \
     -type f ! -name '*.sock' -print0 2>/dev/null | sort -z | xargs -0 md5sum > "$out"
wc -l < "$out"

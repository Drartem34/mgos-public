#!/bin/bash
# Індикатор миші для waybar kiosk: заряд беспровідної миші. Без миші — порожній текст (модуль ховається).
# Викликається waybar раз на 120 с (без фонового процесу).
for d in /sys/class/power_supply/*; do
    [ -r "$d/capacity" ] || continue
    [ "$(cat "$d/scope" 2>/dev/null)" = Device ] || continue
    n=$(cat "$d/model_name" 2>/dev/null)
    case "${n,,}" in *mouse*|*mx\ *|*pebble*|*lift*|*g[0-9][0-9][0-9]*) ;; *) continue;; esac
    c=$(cat "$d/capacity"); st=$(cat "$d/status" 2>/dev/null)
    [ "$st" = Charging ] && ic="󰦋⚡" || ic="󰦋"
    cls=normal; [ "$c" -le 15 ] && cls=low
    echo "{\"text\":\"$ic $c%\",\"tooltip\":\"$n: $c%\",\"class\":\"$cls\"}"; exit 0
done
echo '{"text":"","tooltip":""}'

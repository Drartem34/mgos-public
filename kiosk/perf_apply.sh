#!/usr/bin/env bash
# ============================================================================
#  kioskOS #124: енергоощадні правки kiosk-сесії на ЖИВУ систему (з відкатом)
#    ./kiosk/perf_apply.sh            — застосувати (бекап *.pre124 поруч)
#    ./kiosk/perf_apply.sh --revert   — повернути з бекапу
#  Що міняє (лише kiosk-файли, mgOS не чіпає):
#    ~/.config/hyprland/kiosk.conf  : misc:vfr false→true, cursor:no_hardware_cursors true→2
#    ~/.config/waybar/kiosk.jsonc   : cpu interval 10→20, memory 15→30
#  Діє з наступного входу в kiosk (у kiosk.conf disable_autoreload = true).
#  Демонів не додає.
# ============================================================================
set -euo pipefail
HC=$HOME/.config/hyprland/kiosk.conf
WB=$HOME/.config/waybar/kiosk.jsonc

if [ "${1:-}" = "--revert" ]; then
    for f in "$HC" "$WB"; do
        if [ -f "$f.pre124" ]; then mv -f "$f.pre124" "$f"; echo "повернуто: $f"; else echo "немає бекапу: $f.pre124"; fi
    done
    exit 0
fi

[ -f "$HC" ] || { echo "Немає $HC — це не kiosk-машина."; exit 1; }
for f in "$HC" "$WB"; do [ -f "$f" ] && [ ! -f "$f.pre124" ] && cp -a "$f" "$f.pre124"; done

sed -i -E 's/^([[:space:]]*)vfr[[:space:]]*=[[:space:]]*false/\1vfr = true/' "$HC"
sed -i -E 's/^([[:space:]]*)no_hardware_cursors[[:space:]]*=[[:space:]]*true/\1no_hardware_cursors = 2/' "$HC"
if [ -f "$WB" ]; then
    sed -i -E 's/"interval": 10$/"interval": 20/; s/"interval": 15$/"interval": 30/' "$WB"
fi

grep -nE '^\s*(vfr|no_hardware_cursors)\s*=' "$HC"
[ -f "$WB" ] && grep -n '"interval"' "$WB"
if command -v Hyprland >/dev/null; then
    Hyprland --verify-config -c "$HC" >/dev/null 2>&1 && echo "конфіг OK" || echo "⚠ verify-config скаржиться — перевір або --revert"
fi
echo "Готово. Діє з наступного входу в kiosk. Відкат: $0 --revert"

#!/bin/sh
# Пауза анімованих шпалер kiosk під вікнами. Запускає лише kiosk-wall.sh при MODE=symbols_anim і PAUSE_COVERED=1.
# Без polling: блокуюче читання socket2 Hyprland (socat), ~0% CPU. Сам завершується, коли зникає mpvpaper
# або закривається сесія Hyprland (socket2 зникає → socat виходить).
SOCK=/tmp/kiosk-mpv-socket
EV="$XDG_RUNTIME_DIR/hypr/$HYPRLAND_INSTANCE_SIGNATURE/.socket2.sock"
[ -S "$EV" ] || exit 0
STATE="" PAUSE_COVERED=1 PAUSE_BATTERY=1 HOT_C=60 HOT=0 TRANSLUCENT="kitty"
[ -f "$HOME/.config/kioskOS/wallpaper.env" ] && . "$HOME/.config/kioskOS/wallpaper.env"
# датчик пакета CPU (x86_pkg_temp), один раз при старті; читається лише на подіях Hyprland
TZ=""
for z in /sys/class/thermal/thermal_zone*; do [ "$(cat "$z/type" 2>/dev/null)" = x86_pkg_temp ] && TZ="$z/temp" && break; done

# 1 — гаряче: пауза при ≥HOT_C, оживає лише нижче HOT_C-10 (гістерезис)
hot() {
  [ -n "$TZ" ] && [ "${HOT_C:-0}" -gt 0 ] || { HOT=0; return; }
  t=$(( $(cat "$TZ" 2>/dev/null || echo 0) / 1000 ))
  if [ "$HOT" = 1 ]; then [ "$t" -ge $((HOT_C-10)) ] && HOT=1 || HOT=0
  else [ "$t" -ge "$HOT_C" ] && HOT=1 || HOT=0; fi
}

# 1 — активний робочий стіл закритий вікнами на ≥85% (fullscreen = завжди), інакше 0.
covered() {
  aw=$(hyprctl activeworkspace | awk 'NR==1{print $3; exit}')
  hyprctl activeworkspace | grep -q 'hasfullscreen: 1' && { echo 1; return; }
  # площа сфокусованого монітора без зарезервованого (панель) — reserved: ліво верх право низ
  area=$(hyprctl monitors | awk '
    /^Monitor / { w=0 }
    /^\t[0-9]+x[0-9]+@/ { split($1,a,/[x@]/); W=a[1]; H=a[2] }
    /^\treserved: / { L=$2; T=$3; R=$4; B=$5 }
    /^\tfocused: yes/ { print (W-L-R)*(H-T-B); exit }')
  # сума площ видимих вікон цього столу (перекриття не віднімаються — у kiosk вікна плиткою)
  # #155: напівпрозорі вікна (kitty background_opacity 0.7) шпалери НЕ закривають — їх не рахуємо
  hyprctl clients | awk -v ws="$aw" -v area="$area" -v tr=" $TRANSLUCENT " '
    function flush() { if (on && vis) sum+=sz; on=0; vis=1; sz=0 }
    /^Window /       { flush() }
    /^\tmapped: 0/   { vis=0 }
    /^\thidden: 1/   { vis=0 }
    /^\tsize: /      { split($2,s,","); sz=s[1]*s[2] }
    /^\tworkspace: / { on=($2==ws) }
    /^\tclass: /     { if (index(tr, " " $2 " ")) vis=0 }
    END { flush(); print (area>0 && sum*100 >= area*85) ? 1 : 0 }'
}

apply() {
  pgrep -x mpvpaper >/dev/null || exit 0
  c=0; [ "$PAUSE_COVERED" = 1 ] && c=$(covered)
  # «Пауза на батареї»: на батареї не оживляти
  [ "$PAUSE_BATTERY" = 1 ] && grep -qx Discharging /sys/class/power_supply/BAT*/status 2>/dev/null && c=1
  # перегрів пакета CPU ≥HOT_C (HOT_C=0 — вимкнено)
  hot; [ "$HOT" = 1 ] && c=1
  [ "$c" = "$STATE" ] && return
  STATE=$c
  if [ "$c" = 1 ]; then v=true; else v=false; fi
  printf '{"command":["set_property","pause",%s]}\n' "$v" | socat - "UNIX-CONNECT:$SOCK" >/dev/null 2>&1 || STATE=""
}

sleep 1; apply
socat -U - "UNIX-CONNECT:$EV" 2>/dev/null | while IFS= read -r line; do
  case "$line" in
    workspace\>\>*|openwindow\>\>*|closewindow\>\>*|movewindow\>\>*|fullscreen\>\>*|changefloatingmode\>\>*|activewindowv2\>\>*|focusedmon\>\>*|activespecial\>\>*) apply ;;
  esac
done

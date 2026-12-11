#!/bin/sh
# Шпалери kiosk. MODE: none (за замовчуванням, нуль процесів) | symbols (статичний кадр, swaybg) | symbols_anim (відео-цикл, mpvpaper).
# Налаштування з Налаштувань → Kiosk: PAUSE_COVERED=1 (пауза під вікнами/fullscreen), PAUSE_BATTERY=1 (на батареї — стоїть кадр).
ENV="$HOME/.config/kioskOS/wallpaper.env"
MODE=none PAUSE_COVERED=1 PAUSE_BATTERY=1 ECO=1 HOT_C=60
[ -f "$ENV" ] && . "$ENV"
pkill -x swaybg 2>/dev/null; pkill -x mpvpaper 2>/dev/null; pkill -f kiosk-wall-watch.sh 2>/dev/null
D="$HOME/.local/share/mgos/ascii_walls"
case "$MODE" in
  symbols)
    [ -f "$D/yae-miko_kiosk_dark.png" ] && setsid swaybg -m fill -i "$D/yae-miko_kiosk_dark.png" >/dev/null 2>&1 & ;;
  symbols_anim)
    # #155: кожен кадр будить CPU/iGPU і змушує Hyprland перемальовувати весь екран.
    # Виміри від батареї (пауза ≈7 Вт): 1080p 6 к/с ≈22 Вт, 540p 6 к/с ≈12 Вт, 540p 3 к/с ≈11 Вт.
    # Тому: 960x540 з апскейлом, sw-декод (малий кадр дешевший за пробудження відеоблоку), ECO=1 → 3 к/с.
    V="$D/yae-miko_kiosk_dark_540.mp4"; [ -f "$V" ] || V="$D/yae-miko_kiosk_dark.mp4"; [ -f "$V" ] || exit 0
    SPD=1; [ "${ECO:-1}" = 1 ] && SPD=0.5
    O="loop-file=inf no-audio hwdec=no vo=gpu panscan=1.0 profile=fast scale=bilinear dscale=bilinear cache=no demuxer-max-bytes=512KiB demuxer-max-back-bytes=128KiB interpolation=no deband=no dither=no video-sync=desync framedrop=vo no-osc speed=$SPD"
    if [ "$PAUSE_BATTERY" = 1 ] && grep -qx Discharging /sys/class/power_supply/BAT*/status 2>/dev/null; then O="$O pause"; fi
    # mpvpaper -p у Hyprland не працює → пауза через IPC + слухач подій (лише в цьому режимі, сам гасне з mpvpaper)
    O="$O input-ipc-server=/tmp/kiosk-mpv-socket"
    setsid nice -n 19 mpvpaper -o "$O" '*' "$V" >/dev/null 2>&1 &
    # слухач потрібен і для паузи під вікнами, і для батареї/перегріву (перевірка лише на подіях Hyprland)
    setsid nice -n 19 sh "$HOME/.config/hyprland/kioskOS/kiosk-wall-watch.sh" >/dev/null 2>&1 & ;;
esac
exit 0

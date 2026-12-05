#!/bin/bash
# Автотест скріншотів UI SYSui у темній і світлій темі — повністю ПРИХОВАНО:
#  - віджети збираються в окремі тестові копії (/tmp/ui_shots/bin), встановлені бінарники не чіпаються;
#  - запускаються під GDK_BACKEND=broadway (нічого не з'являється на екрані; без headless-виходів Hyprland);
#  - вікно рендерить саме себе (shot_hook.h, env MGOS_SHOT) → PNG;
#  - тема — gsettings в ІЗОЛЬОВАНОМУ dbus-run-session (реальний dconf не чіпаємо);
#  - HOME підмінено на /tmp/ui_shots/home, сокети *.sock живого SYSui не чіпаються; HYPRLAND_* прибрано.
# Використання: tests/ui_shots.sh [віджет...]   (без аргументів — усі). Результат: /tmp/ui_shots/<dark|light>/<віджет>.png
# Код виходу: 0 — усе OK, 1 — є порожні/збої.
SELF="$(readlink -f "$0")"
SRC="$(dirname "$SELF")/.."
OUT=/tmp/ui_shots
ALL=(dock topbar runner_osd cc_osd osd_hub clipboard_osd powermenu_osd about_osd dashboard wallpapers)

if [ "$1" != "--inner" ]; then
    # Не працювати в kiosk-сесії
    if pgrep -x kiosk >/dev/null 2>&1 || [ -n "$MGOS_KIOSK" ]; then echo "kiosk-сесія — пропуск"; exit 0; fi
    WIDGETS=("$@"); [ ${#WIDGETS[@]} -eq 0 ] && WIDGETS=("${ALL[@]}")
    mkdir -p "$OUT/bin" "$OUT/dark" "$OUT/light"
    rm -f "$OUT"/dark/*.png "$OUT"/light/*.png
    # 1) збірка тестових копій (лише якщо джерело новіше)
    FLAGS="$(pkg-config --cflags --libs gtk4 gtk4-layer-shell-0 gio-unix-2.0)"
    pids=()
    for w in "${WIDGETS[@]}"; do
        s="$SRC/${w%_osd}.cpp"; [ -f "$SRC/$w.cpp" ] && s="$SRC/$w.cpp"
        case "$w" in runner_osd) s="$SRC/runner.cpp";; cc_osd) s="$SRC/cc.cpp";; esac
        [ -f "$s" ] || { echo "немає джерела для $w"; continue; }
        if [ ! -x "$OUT/bin/$w" ] || [ "$s" -nt "$OUT/bin/$w" ] || [ "$SRC/shot_hook.h" -nt "$OUT/bin/$w" ] || [ "$SRC/sysui_common.h" -nt "$OUT/bin/$w" ]; then
            X=""; [ "$w" = dock ] && X="$(pkg-config --cflags --libs libinput libudev)"
            ( g++ -std=c++17 -O0 "$s" -o "$OUT/bin/$w" $FLAGS $X 2>"$OUT/bin/$w.log" || rm -f "$OUT/bin/$w" ) &
            pids+=($!)
        fi
    done
    for p in "${pids[@]}"; do wait "$p"; done
    # 2) ізольований HOME
    H="$OUT/home"; rm -rf "$H"; mkdir -p "$H/.config/SYSui" "$H/.cache" "$H/.local/share"
    for f in "$SRC"/*; do case "$f" in *.sock|*/tests) ;; *) ln -s "$f" "$H/.config/SYSui/";; esac; done
    [ -d "$HOME/.config/megumin-os" ] && cp -r "$HOME/.config/megumin-os" "$H/.config/"
    [ -d "$HOME/.cache/wal" ] && cp -r "$HOME/.cache/wal" "$H/.cache/"
    for d in icons applications fonts; do [ -e "$HOME/.local/share/$d" ] && ln -s "$HOME/.local/share/$d" "$H/.local/share/$d"; done
    # 3) усе решта — в ізольованій dbus-сесії
    # HOME/XDG підміняємо ДО dbus-run-session: dconf-service активується з цим оточенням і пише в фейковий HOME,
    # а не в реальний ~/.config/dconf (інакше змінюється тема справжньої сесії!)
    exec env -u HYPRLAND_INSTANCE_SIGNATURE -u WAYLAND_DISPLAY -u DISPLAY -u DBUS_SESSION_BUS_ADDRESS \
        HOME="$H" XDG_CONFIG_HOME="$H/.config" XDG_CACHE_HOME="$H/.cache" XDG_DATA_HOME="$H/.local/share" \
        dbus-run-session -- bash "$SELF" --inner "${WIDGETS[@]}"
fi

# ---------------- inner (усередині ізольованого dbus) ----------------
shift
WIDGETS=("$@")
H="$OUT/home"
[ "$HOME" = "$H" ] || { echo "ізоляція HOME не діє — стоп"; exit 9; }
unset HYPRLAND_INSTANCE_SIGNATURE WAYLAND_DISPLAY DISPLAY
export HOME="$H" XDG_CONFIG_HOME="$H/.config" XDG_CACHE_HOME="$H/.cache" XDG_DATA_HOME="$H/.local/share"
export XDG_DATA_DIRS="/usr/local/share:/usr/share" GDK_BACKEND=broadway BROADWAY_DISPLAY=:77 GSK_RENDERER=cairo
gtk4-broadwayd :77 >/dev/null 2>&1 & BW=$!
trap 'kill $BW 2>/dev/null' EXIT
sleep 1
# isolated dconf: перевірка, що gsettings пише не в реальний профіль
gsettings set org.gnome.desktop.interface color-scheme prefer-dark 2>/dev/null
rc_all=0
printf '%-16s %-10s %-10s\n' "віджет" "dark" "light"
declare -A RES
for theme in dark light; do
    gsettings set org.gnome.desktop.interface color-scheme "prefer-$theme" 2>/dev/null
    for w in "${WIDGETS[@]}"; do
        if [ ! -x "$OUT/bin/$w" ]; then RES[$theme,$w]="ЗБІРКА❌"; rc_all=1; continue; fi
        MGOS_SHOT="$OUT/$theme/$w.png" timeout 20 "$OUT/bin/$w" >"$OUT/$theme/$w.log" 2>&1
        rc=$?
        case $rc in
            0) RES[$theme,$w]="OK";;
            4) RES[$theme,$w]="порожньо"; rc_all=1;;
            3) RES[$theme,$w]="немає вікон"; rc_all=1;;
            *) RES[$theme,$w]="збій($rc)"; rc_all=1;;
        esac
        [ -s "$OUT/$theme/$w.png" ] || { [ "${RES[$theme,$w]}" = OK ] && RES[$theme,$w]="немає PNG" && rc_all=1; }
    done
done
for w in "${WIDGETS[@]}"; do printf '%-16s %-10s %-10s\n' "$w" "${RES[dark,$w]}" "${RES[light,$w]}"; done
echo "PNG: $OUT/{dark,light}/<віджет>.png   логи: *.log поруч"
exit $rc_all

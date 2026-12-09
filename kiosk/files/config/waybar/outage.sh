#!/bin/bash
# Індикатор світла для waybar kiosk (виклик раз на 60 с самим waybar, без фонового процесу).
#   ● зелений — світло є | ● сірий — за графіком світла нема | ● червоний — екстрене відключення
# Джерело графіка: 1) група Yasno з ~/.config/kioskOS/outage.env (GROUP=3.1 REGION=25 DSO=902; задається в Налаштуваннях → OSD)
#                  2) ручний ~/.config/kioskOS/outages.conf: «HH:MM-HH:MM» щодня або «YYYY-MM-DD HH:MM-HH:MM»
# Екстрене: файл ~/.config/kioskOS/outage_emergency (видалити — світло повернулось).
# Плашка kpow: за 3 год / 1 год / 15 хв до відключення, коли світло зникло, коли повернулось, при екстреному.
K=$HOME/.config/kioskOS; CONF=${OUTAGE_CONF:-$K/outages.conf}; EMERG=$K/outage_emergency
CACHE=$HOME/.cache/kioskOS/outage.cache
STATE=${XDG_RUNTIME_DIR:-/tmp}/kpow.state
KPOW=$HOME/.config/hyprland/kioskOS/osd/kpow
GREEN='#3ddc84'; GRAY='#8a8a8a'; RED='#ff453a'
dot() { echo "{\"text\":\"<span foreground='$1'>●</span>$2\",\"tooltip\":\"$3\",\"class\":\"$4\"}"; }
show() { [ -x "$KPOW" ] && setsid -f "$KPOW" "$@" >/dev/null 2>&1 </dev/null; }
fmt() { printf '%(%H:%M)T' "$1"; }
printf -v now '%(%s)T' -1
read -r hh mm ss < <(printf '%(%H %M %S)T\n' -1)
mid=$(( now - 10#$hh*3600 - 10#$mm*60 - 10#$ss ))
hm() { local h=${1%%:*} m=${1##*:}; echo $(( 10#$h*3600 + 10#$m*60 )); }

if [ -e "$EMERG" ]; then
    m=$(stat -c %Y "$EMERG")
    [ "$(cat "$STATE.emerg" 2>/dev/null)" = "$m" ] || { echo "$m" > "$STATE.emerg"; show emerg; }
    dot "$RED" "" "Екстрене відключення світла" emergency; exit 0
fi
rm -f "$STATE.emerg"

cands=(); src=""
if [ -r "$K/outage.env" ] && grep -q '^GROUP=.' "$K/outage.env"; then
    src=yasno
    if [ ! -e "$CACHE" ] || [ $(( now - $(stat -c %Y "$CACHE") )) -gt 1800 ]; then setsid -f "$(dirname "$0")/outage-fetch.sh" >/dev/null 2>&1 </dev/null; fi
    [ -r "$CACHE" ] && while read -r s e; do [ -n "$e" ] && cands+=("$s $e"); done < "$CACHE"
elif [ -r "$CONF" ]; then
    src=manual
    while read -r a b; do
        case "$a" in ''|\#*) continue;; esac
        if [[ "$a" == [0-9][0-9]:*-* && -z "$b" ]]; then
            s=$(hm "${a%-*}"); e=$(hm "${a#*-}"); [ $e -le $s ] && e=$((e+86400))
            for d in -1 0 1; do cands+=("$((mid+d*86400+s)) $((mid+d*86400+e))"); done
        elif [[ "$a" == [0-9][0-9][0-9][0-9]-* && "$b" == *-* ]]; then
            base=$(date -d "$a" +%s 2>/dev/null) || continue
            s=$(hm "${b%-*}"); e=$(hm "${b#*-}"); [ $e -le $s ] && e=$((e+86400)); cands+=("$((base+s)) $((base+e))")
        fi
    done < "$CONF"
fi
[ -n "$src" ] || { dot "$GRAY" "" "Графік не налаштовано: Налаштування → OSD → Світло" none; exit 0; }

cur_end=0; next=0; next_end=0
for c in "${cands[@]}"; do
    s=${c% *}; e=${c#* }
    if [ $s -le $now ] && [ $now -lt $e ]; then [ $e -gt $cur_end ] && cur_end=$e
    elif [ $s -gt $now ] && { [ $next -eq 0 ] || [ $s -lt $next ]; }; then next=$s; next_end=$e; fi
done

# перехід «є ↔ нема»: плашка лише при зміні стану (на першому запуску мовчимо)
mode=ok; [ $cur_end -gt 0 ] && mode=off
prev=$(cat "$STATE.mode" 2>/dev/null); echo "$mode" > "$STATE.mode"
if [ -n "$prev" ] && [ "$prev" != "$mode" ]; then
    if [ $mode = off ]; then show off "$(fmt $cur_end)"; else show on "$([ $next -gt 0 ] && fmt $next)"; fi
fi

if [ $mode = off ]; then
    dot "$GRAY" " до $(fmt $cur_end)" "Світла нема за графіком, повернеться о $(fmt $cur_end)" off; exit 0
fi
if [ $next -eq 0 ]; then dot "$GREEN" "" "Світло є. Відключень у графіку немає" ok; exit 0; fi

mins=$(( (next - now + 59) / 60 ))
tip="Світло є. Наступне відключення о $(fmt $next), світло буде о $(fmt $next_end) (через $((mins/60)) год $((mins%60)) хв)"
if [ $mins -le 180 ]; then
    T=180; [ $mins -le 60 ] && T=60; [ $mins -le 15 ] && T=15
    read -r ss0 st0 2>/dev/null < "$STATE"
    if [ "$ss0" != "$next" ] || [ "${st0:-999}" -gt $T ]; then echo "$next $T" > "$STATE"; show warn "$mins" "$(fmt $next)" "$(fmt $next_end)"; fi
    dot "$GREEN" " $((mins/60)):$(printf %02d $((mins%60)))" "$tip" warn
else
    dot "$GREEN" "" "$tip" ok
fi

#!/bin/bash
# Живий тест rime-osd у поточній сесії (RIME_TEST=1) + заміри енергоспоживання у спокої.
# Результати: ~/.config/rime/state/test/
OUT="$HOME/.config/rime/state/test"; mkdir -p "$OUT"
BIN="$HOME/.config/rime/bin/rime-osd"
export RIME_TEST=1
pkill -x rime-osd 2>/dev/null; sleep 0.3
"$BIN" vol & sleep 0.6           # перший виклик стартує демон і показує OSD
grim "$OUT/osd_vol_open.png"
sleep 0.2; "$BIN" vol; sleep 0.1; grim "$OUT/osd_vol_repeat.png"   # клієнтський режим
"$BIN" bri; sleep 0.5; grim -g "0,0 1920x120" "$OUT/osd_bri_top.png"
sleep 2.6; grim -g "0,0 1920x120" "$OUT/osd_hidden_top.png"
pid=$(pgrep -x rime-osd | head -1)
echo "rime-osd pids: $(pgrep -x rime-osd | tr '\n' ' ')" > "$OUT/energy.txt"
cs() { awk '/voluntary_ctxt_switches/{s+=$2} END{print s}' /proc/$1/status; }
declare -A A
mg=$(pgrep -f 'SYSui/bin/(volume_osd|brightness_osd|topbar|dock)' | tr '\n' ' ')
for p in $pid $mg; do A[$p]=$(cs $p); done
sleep 20
{
echo "== ctxt switches за 20 с спокою (≈ wakeups) =="
for p in $pid $mg; do
  echo "$(ps -o comm= -p $p) pid=$p cs=$(( $(cs $p) - ${A[$p]} )) cputime=$(ps -o time= -p $p) rss_kb=$(ps -o rss= -p $p)"
done
} >> "$OUT/energy.txt"
pkill -x rime-osd
echo "after pkill: $(pgrep -x rime-osd | wc -l) rime-osd left" >> "$OUT/energy.txt"
cat "$OUT/energy.txt"

#!/bin/bash
# bounce199.sh X — ПКМ по іконці в (X, 1040), потім закриття SIGHUP і покадрові заміри
S=/home/doki/.local/share/mgos/recovery/scratch
X=${1:-900}
OUT=/tmp/b199; rm -rf $OUT; mkdir -p $OUT
lay(){ hyprctl layers -j | python3 -c 'import json,sys;d=json.load(sys.stdin);print(*[f"{x["y"]},{x["h"]}" for m in d for l in d[m]["levels"] for x in d[m]["levels"][l] if x["namespace"]=="dock"])'; }
cli(){ hyprctl clients -j | python3 -c 'import json,sys;print(*[f"{c["class"]}@{c["at"]}{c["size"]}" for c in json.load(sys.stdin) if c["workspace"]["id"]>0 and not c["hidden"]][:3])'; }
echo "BEFORE layer=$(lay) clients=$(cli)"
hyprctl dispatch movecursor $X 1040 >/dev/null
python3 $S/uclick3.py right >/dev/null 2>&1
sleep 0.6
echo "OPEN layer=$(lay) clients=$(cli)"
grim -g "700,600 520x480" $OUT/open.png
pkill -HUP -x dock
for i in $(seq -w 1 14); do grim -g "700,600 520x480" $OUT/c$i.png & echo "t$i $(date +%s%3N) layer=$(lay)"; sleep 0.02; done
wait
sleep 0.4
echo "AFTER layer=$(lay) clients=$(cli)"

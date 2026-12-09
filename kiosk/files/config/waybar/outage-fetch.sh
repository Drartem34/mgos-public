#!/bin/bash
# Завантажує планові відключення Yasno для групи з ~/.config/kioskOS/outage.env → ~/.cache/kioskOS/outage.cache
# («початок кінець» в epoch, по рядку). Запускає outage.sh у фоні, лише коли кеш старший за 30 хв; не демон.
ENV=$HOME/.config/kioskOS/outage.env; OUT=$HOME/.cache/kioskOS/outage.cache
[ -r "$ENV" ] && . "$ENV"
[ -n "$GROUP" ] || exit 0
mkdir -p "$(dirname "$OUT")"
curl -sf -m 15 "https://app.yasno.ua/api/blackout-service/public/shutdowns/regions/${REGION:-25}/dsos/${DSO:-902}/planned-outages" \
 | python3 -I -c '
import json,sys,datetime
d=json.load(sys.stdin)[sys.argv[1]]
iv=[]
for day in ("today","tomorrow"):
    x=d.get(day) or {}
    if "date" not in x: continue
    base=datetime.datetime.fromisoformat(x["date"]).timestamp()
    for s in x.get("slots",[]):
        if s.get("type")=="Definite":
            a,b=base+s["start"]*60,base+s["end"]*60
            if iv and iv[-1][1]==a: iv[-1][1]=b
            else: iv.append([a,b])
print("\n".join("%d %d"%(a,b) for a,b in iv))' "$GROUP" > "$OUT.tmp" && mv "$OUT.tmp" "$OUT" || rm -f "$OUT.tmp"
touch "$OUT" 2>/dev/null

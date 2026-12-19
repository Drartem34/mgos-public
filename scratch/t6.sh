#!/bin/bash
# t6.sh X Y BTN [png] — рух курсора, клік через uinput, скрін
S=/home/doki/.local/share/mgos/recovery/scratch
hyprctl dispatch movecursor "$1" "$2" >/dev/null
python3 -I $S/uclick3.py "$3" 0.05
sleep 0.5
[ -n "$4" ] && grim "$4"
hyprctl layers -j | python3 -c 'import json,sys;d=json.load(sys.stdin)
for m,v in d.items():
  for l,ls in v["levels"].items():
    for x in ls:
      if x["namespace"].startswith("mgos") or "dock" in x["namespace"]: print(m,l,x["namespace"],x["x"],x["y"],x["w"],x["h"])'
hyprctl binds -j | grep -c '"mouse:272"'

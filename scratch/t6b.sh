#!/bin/bash
# t6b.sh — next і повзунок гучності в панелі Spotify (панель має бути відкрита)
S=/home/doki/.local/share/mgos/recovery/scratch
echo "title до: $(playerctl -p spotify metadata title)"
bash $S/t6.sh 1060 810 left | tail -1
echo "title після next: $(playerctl -p spotify metadata title)"
echo "vol до: $(playerctl -p spotify volume)"
bash $S/t6.sh 880 852 left | tail -1
sleep 0.5
echo "vol після: $(playerctl -p spotify volume)"
grim -g "700,600 520x480" /tmp/b199/r6_4c.png

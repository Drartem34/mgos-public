#!/bin/bash
# t6d.sh X Y — відкрити панель Spotify і одразу клікнути (X,Y); вивести стан spotify до/після
S=/home/doki/.local/share/mgos/recovery/scratch
st() { echo "$(playerctl -p spotify status) | $(playerctl -p spotify metadata title) | vol $(playerctl -p spotify volume)"; }
echo "до:    $(st)"
bash $S/t6.sh 882 1037 right | tail -1
bash $S/t6.sh "$1" "$2" left | tail -1
sleep 0.7
echo "після: $(st)"

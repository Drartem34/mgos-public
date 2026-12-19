#!/bin/bash
# t6c.sh — чи панель сама закривається: відкрити, чекати, змінити стан плеєра
S=/home/doki/.local/share/mgos/recovery/scratch
b() { echo "$1 binds272=$(hyprctl binds -j | grep -c '"mouse:272"')"; }
bash $S/t6.sh 882 1037 right >/dev/null
b "відкрито"; sleep 3; b "через 3с"
playerctl -p spotify play; sleep 2; b "після play (зовні)"
playerctl -p spotify pause; sleep 2; b "після pause (зовні)"

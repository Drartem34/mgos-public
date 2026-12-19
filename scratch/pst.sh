#!/bin/bash
# pst.sh [cmd] — playerctl spotify: опц. команда, потім статус через 0/1/3 с
[ -n "$1" ] && playerctl -p spotify "$1"
for t in 0 1 2; do echo "$(playerctl -p spotify status) $(playerctl -p spotify position)"; sleep 1; done

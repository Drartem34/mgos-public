# knet — панель Wi-Fi/Bluetooth для kiosk (Super+E). Чистий C: wayland-client + layer-shell + xkbcommon.
# Встановлення в kiosk: make && cp knet ~/.config/hyprland/kioskOS/osd/knet
#   kiosk.conf: bind = $mod, E, exec, /home/doki/.config/hyprland/kioskOS/osd/knet
CC ?= gcc
XDG = /usr/share/wayland-protocols/stable/xdg-shell/xdg-shell.xml
knet: knet.c font_part.inc wlr-layer-shell-unstable-v1.xml
	wayland-scanner client-header wlr-layer-shell-unstable-v1.xml wlr-layer-shell.h
	wayland-scanner private-code  wlr-layer-shell-unstable-v1.xml wlr-layer-shell.c
	wayland-scanner private-code  $(XDG) xdg-shell.c
	$(CC) -Os -s -Wall -ffunction-sections -fdata-sections -Wl,--gc-sections knet.c wlr-layer-shell.c xdg-shell.c -o knet -lwayland-client -lwayland-cursor -lxkbcommon -lm
	rm -f wlr-layer-shell.h wlr-layer-shell.c xdg-shell.c
clean:
	rm -f knet

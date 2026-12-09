# mgos-kosd — «Нове OSD (Beta)»: чистий C, wayland-client + layer-shell. Збірка: make -C ~/.config/SYSui/src/mgosd
# Протокол layer-shell беремо з kiosk-копії (лише читаємо, kiosk не чіпаємо) або з локальної, якщо є.
CC ?= gcc
XDG = /usr/share/wayland-protocols/stable/xdg-shell/xdg-shell.xml
WLR := $(firstword $(wildcard wlr-layer-shell-unstable-v1.xml) $(wildcard $(HOME)/.local/share/mgos/recovery/kiosk/files/config/hyprland/kioskOS/osd/wlr-layer-shell-unstable-v1.xml) $(wildcard /usr/share/wlr-protocols/unstable/wlr-layer-shell-unstable-v1.xml))
OUT = ../../bin/mgos-kosd
all: $(OUT)
$(OUT): mgos-kosd.c
	wayland-scanner client-header $(WLR) wlr-layer-shell.h
	wayland-scanner private-code  $(WLR) wlr-layer-shell.c
	wayland-scanner client-header $(XDG) xdg-shell.h
	wayland-scanner private-code  $(XDG) xdg-shell.c
	$(CC) -Os -s -Wall -ffunction-sections -fdata-sections -Wl,--gc-sections mgos-kosd.c wlr-layer-shell.c xdg-shell.c -o $(OUT) -lwayland-client -lm
	rm -f wlr-layer-shell.h wlr-layer-shell.c xdg-shell.h xdg-shell.c
clean:
	rm -f $(OUT)

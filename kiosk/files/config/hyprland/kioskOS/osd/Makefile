# kosd (гучність/яскравість) і kpow (попередження про відключення світла) — чистий C, wayland-client + layer-shell, без GTK/cairo
CC ?= gcc
XDG = /usr/share/wayland-protocols/stable/xdg-shell/xdg-shell.xml
all: kosd kpow
kosd kpow: kosd.c kpow.c wlr-layer-shell-unstable-v1.xml
	wayland-scanner client-header wlr-layer-shell-unstable-v1.xml wlr-layer-shell.h
	wayland-scanner private-code  wlr-layer-shell-unstable-v1.xml wlr-layer-shell.c
	wayland-scanner client-header $(XDG) xdg-shell.h
	wayland-scanner private-code  $(XDG) xdg-shell.c
	$(CC) -Os -s -Wall -ffunction-sections -fdata-sections -Wl,--gc-sections kosd.c wlr-layer-shell.c xdg-shell.c -o kosd -lwayland-client -lm
	$(CC) -Os -s -Wall -ffunction-sections -fdata-sections -Wl,--gc-sections kpow.c wlr-layer-shell.c xdg-shell.c -o kpow -lwayland-client -lm
	rm -f wlr-layer-shell.h wlr-layer-shell.c xdg-shell.h xdg-shell.c
clean:
	rm -f kosd kpow

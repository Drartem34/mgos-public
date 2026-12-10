# kosd (гучність/яскравість/трек з обкладинкою) і kpow (попередження про відключення світла) — чистий C, wayland-client + layer-shell, libpng/libjpeg для обкладинок
CC ?= gcc
XDG = /usr/share/wayland-protocols/stable/xdg-shell/xdg-shell.xml
all: kosd kpow
kosd kpow: kosd.c kpow.c wlr-layer-shell-unstable-v1.xml
	wayland-scanner client-header wlr-layer-shell-unstable-v1.xml wlr-layer-shell.h
	wayland-scanner private-code  wlr-layer-shell-unstable-v1.xml wlr-layer-shell.c
	wayland-scanner client-header $(XDG) xdg-shell.h
	wayland-scanner private-code  $(XDG) xdg-shell.c
	$(CC) -Os -s -Wall -ffunction-sections -fdata-sections -Wl,--gc-sections kosd.c wlr-layer-shell.c xdg-shell.c -o kosd -lwayland-client -lm -lpng -ljpeg
	$(CC) -Os -s -Wall -ffunction-sections -fdata-sections -Wl,--gc-sections kpow.c wlr-layer-shell.c xdg-shell.c -o kpow -lwayland-client -lm
	rm -f wlr-layer-shell.h wlr-layer-shell.c xdg-shell.h xdg-shell.c
# тест рендера без Wayland: зберігає kosd_test.png (не входить у all)
test: kosd.c kosd_test.c wlr-layer-shell-unstable-v1.xml
	wayland-scanner client-header wlr-layer-shell-unstable-v1.xml wlr-layer-shell.h
	wayland-scanner private-code  wlr-layer-shell-unstable-v1.xml wlr-layer-shell.c
	wayland-scanner client-header $(XDG) xdg-shell.h
	wayland-scanner private-code  $(XDG) xdg-shell.c
	$(CC) -O1 -g -Wall -fsanitize=address,undefined kosd_test.c wlr-layer-shell.c xdg-shell.c -o kosd_test -lwayland-client -lm -lpng -ljpeg
	rm -f wlr-layer-shell.h wlr-layer-shell.c xdg-shell.h xdg-shell.c
	./kosd_test kosd_test.png
clean:
	rm -f kosd kpow kosd_test kosd_test.png

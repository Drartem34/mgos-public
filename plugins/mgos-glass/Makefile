# mgOS «Рідке скло» v4 — Hyprland-плагін. make → mgos-glass.so; hyprctl plugin load $(PWD)/mgos-glass.so
CXX      ?= g++
CXXFLAGS ?= -O2
PKGS     := pixman-1 libdrm hyprland pangocairo libinput libudev wayland-server xkbcommon
FLAGS    := -shared -fPIC -std=c++2b -Wno-deprecated-declarations $(shell pkg-config --cflags $(PKGS))

all: mgos-glass.so

mgos-glass.so: main.cpp
	$(CXX) $(CXXFLAGS) $(FLAGS) main.cpp -o $@ -lGLESv2

# тестова збірка поруч (не перезаписує завантажений mgos-glass.so)
test: main.cpp
	$(CXX) $(CXXFLAGS) $(FLAGS) main.cpp -o mgos-glass-test.so -lGLESv2

clean:
	rm -f mgos-glass.so

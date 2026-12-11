CC ?= gcc
PKG_CONFIG ?= pkg-config

WLR_PKGS = wlroots-0.20 wayland-server pixman-1 xkbcommon gdk-pixbuf-2.0 cairo
WLR_CFLAGS = -Wall -Wextra -Werror -g -O2 -DWLR_USE_UNSTABLE -D_POSIX_C_SOURCE=200809L
WLR_CFLAGS += $(shell $(PKG_CONFIG) --cflags $(WLR_PKGS))
WLR_LIBS = $(shell $(PKG_CONFIG) --libs $(WLR_PKGS)) -lm

BAR_CFLAGS = -Wall -Wextra -Werror -g -O2 -D_POSIX_C_SOURCE=200809L
BAR_CFLAGS += $(shell $(PKG_CONFIG) --cflags gtk4 gio-unix-2.0 librsvg-2.0 cairo)
BAR_LIBS = $(shell $(PKG_CONFIG) --libs gtk4 gio-unix-2.0 librsvg-2.0 cairo) -lm

WAYLAND_PROTOCOLS := $(shell $(PKG_CONFIG) --variable=pkgdatadir wayland-protocols)
WAYLAND_SCANNER := $(shell $(PKG_CONFIG) --variable=wayland_scanner wayland-scanner)

XDG_SHELL_XML := $(WAYLAND_PROTOCOLS)/stable/xdg-shell/xdg-shell.xml

all: tiny-niri tiny-bar tiny-files

xdg-shell-protocol.h: $(XDG_SHELL_XML)
	$(WAYLAND_SCANNER) server-header $< $@

tiny-niri: tiny_niri.c xdg-shell-protocol.h
	$(CC) $(WLR_CFLAGS) -I. -o $@ $< $(WLR_LIBS)

tiny-bar: tiny_bar.c
	$(CC) $(BAR_CFLAGS) -o $@ $< $(BAR_LIBS)

tiny-files: tiny_files.c
	$(CC) $(BAR_CFLAGS) -o $@ $< $(BAR_LIBS)

clean:
	rm -f tiny-niri tiny-bar tiny-files xdg-shell-protocol.h

.PHONY: all clean

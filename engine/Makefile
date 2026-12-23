# Dependencies: gcc make pkgconf wayland libglvnd libwebp
CC      ?= gcc
CFLAGS  ?= -O2
PREFIX  ?= $(HOME)/.local
BUILD   ?= build
PROTO    = xdg-shell wlr-layer-shell-unstable-v1 viewporter fractional-scale-v1
SRC      = main config scene baked offscreen hypr render
WARN     = -Wall -Wextra -Wshadow -Wstrict-prototypes
PKGS     = wayland-client wayland-egl egl glesv2 libwebp
ALL_C    = -std=c11 $(WARN) $(CFLAGS) -Isrc -I$(BUILD) $(shell pkg-config --cflags $(PKGS))
LIBS     = $(shell pkg-config --libs $(PKGS)) -lm
OBJ      = $(SRC:%=$(BUILD)/%.o) $(PROTO:%=$(BUILD)/%-proto.o)

all: $(BUILD)/cosmos-engine

$(BUILD)/cosmos-engine: $(OBJ)
	$(CC) $(LDFLAGS) -o $@ $^ $(LIBS)

$(BUILD)/%.h: protocols/%.xml
	@mkdir -p $(BUILD)
	wayland-scanner client-header $< $@
$(BUILD)/%-proto.c: protocols/%.xml
	@mkdir -p $(BUILD)
	wayland-scanner private-code $< $@
$(BUILD)/%-proto.o: $(BUILD)/%-proto.c
	$(CC) -std=c11 $(CFLAGS) -c -o $@ $<
$(BUILD)/%.o: src/%.c $(wildcard src/*.h) $(PROTO:%=$(BUILD)/%.h)
	$(CC) $(ALL_C) -c -o $@ $<
$(BUILD)/scene.o $(BUILD)/baked.o: $(wildcard shaders/*) src/stars.bin

$(BUILD)/unit: ../test/unit.c $(BUILD)/hypr.o $(BUILD)/config.o
	$(CC) $(ALL_C) -o $@ $^ -lm
test: $(BUILD)/unit
	$(BUILD)/unit

install: all
	install -Dm755 $(BUILD)/cosmos-engine $(DESTDIR)$(PREFIX)/bin/cosmos-engine
	install -Dm755 cosmos $(DESTDIR)$(PREFIX)/bin/cosmos

clean:
	rm -rf $(BUILD)

.PHONY: all test install clean
.SECONDARY:

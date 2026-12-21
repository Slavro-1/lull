CC      ?= gcc
VERSION_FILE := $(wildcard ../VERSION)
LULL_VERSION := $(or $(shell cat $(VERSION_FILE) </dev/null),1.1.0)
VERSION_CPPFLAGS := -DLULL_VERSION='"$(LULL_VERSION)"'
BASE_CFLAGS := -std=c11 -O2 -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation -D_POSIX_C_SOURCE=200809L -DGL_GLEXT_PROTOTYPES
ALL_CFLAGS  := $(BASE_CFLAGS) $(CFLAGS)
PKGS    := sdl2 gl egl gbm cairo pangocairo libpulse-simple x11 xext xrandr zlib wayland-client wayland-egl json-glib-1.0
INC     := $(shell pkg-config --cflags $(PKGS))
LIBS    := $(shell pkg-config --libs $(PKGS)) -lm -lpthread -ldl

LIB_PKGS := gl egl cairo pangocairo libpulse-simple zlib json-glib-1.0
LIB_INC  := $(shell pkg-config --cflags $(LIB_PKGS))
LIB_LIBS := $(shell pkg-config --libs $(LIB_PKGS)) -lm -lpthread -ldl

TARGET  := bin/lull-stage
LIB_TARGET := bin/liblull_engine.so
ASAN_TARGET := bin/lull-stage-asan
SRCS    := src/main.c src/gl_loader.c src/world.c src/pipeline.c src/hud_core.c src/hud_clocks.c src/hud_gallery.c src/hud_inspector.c src/hud_overlays.c src/config_io.c src/platform_x11.c src/platform_wayland.c src/headless.c src/ipc.c src/audio.c src/system_info.c src/png_io.c
LIB_SRCS := src/lull_engine.c src/gl_loader.c src/world.c src/pipeline.c src/hud_core.c src/hud_clocks.c src/audio.c src/system_info.c src/png_io.c
OBJS    := $(SRCS:src/%.c=build/%.o)
LIB_OBJS := $(LIB_SRCS:src/%.c=build-lib/%.o)
ASAN_CFLAGS := -std=c11 -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation -D_POSIX_C_SOURCE=200809L -DGL_GLEXT_PROTOTYPES
ASAN_OBJS := $(SRCS:src/%.c=build-asan/%.o)

LAYER := wlr-layer-shell-unstable-v1
XDG_XML := $(shell pkg-config --variable=pkgdatadir wayland-protocols)/stable/xdg-shell/xdg-shell.xml
# The layer-shell get_popup request references xdg_popup_interface.
PROTOCOLS := $(LAYER)-protocol.o xdg-shell-protocol.o
OBJS += $(addprefix build/,$(PROTOCOLS))
ASAN_OBJS += $(addprefix build-asan/,$(PROTOCOLS))

.PHONY: all lib sanitize clean

all: $(TARGET) $(LIB_TARGET)

lib: $(LIB_TARGET)

sanitize: $(ASAN_TARGET)

$(LIB_TARGET): $(LIB_OBJS)
	@mkdir -p bin
	$(CC) $(ALL_CFLAGS) -shared -o $@ $(LIB_OBJS) $(LIB_LIBS)

build-lib/%.o: src/%.c src/*.h
	@mkdir -p build-lib
	$(CC) $(ALL_CFLAGS) -fPIC -DLULL_ENGINE_LIB $(VERSION_CPPFLAGS) $(LIB_INC) -c $< -o $@

$(TARGET): $(OBJS)
	@mkdir -p bin
	$(CC) $(ALL_CFLAGS) $(LDFLAGS) -o $@ $(OBJS) $(LIBS)

build/%.o: src/%.c src/*.h
	@mkdir -p build
	$(CC) $(ALL_CFLAGS) $(VERSION_CPPFLAGS) $(INC) -I$(@D) -c $< -o $@

$(ASAN_TARGET): $(ASAN_OBJS)
	@mkdir -p bin
	$(CC) $(ASAN_CFLAGS) -o $@ $(ASAN_OBJS) $(LIBS)

build-asan/%.o: src/%.c src/*.h
	@mkdir -p build-asan
	$(CC) $(ASAN_CFLAGS) $(VERSION_CPPFLAGS) $(INC) -I$(@D) -c $< -o $@

build/main.o build-asan/main.o: Makefile $(VERSION_FILE)

build/platform_wayland.o: build/$(LAYER)-client-protocol.h
build-asan/platform_wayland.o: build-asan/$(LAYER)-client-protocol.h

build/$(LAYER)-client-protocol.h build-asan/$(LAYER)-client-protocol.h: protocols/$(LAYER).xml
	@mkdir -p $(@D)
	wayland-scanner client-header $< $@

build/$(LAYER)-protocol.c build-asan/$(LAYER)-protocol.c: protocols/$(LAYER).xml
	@mkdir -p $(@D)
	wayland-scanner private-code $< $@

build/xdg-shell-protocol.c build-asan/xdg-shell-protocol.c: $(XDG_XML)
	@mkdir -p $(@D)
	wayland-scanner private-code $< $@

build/%-protocol.o: build/%-protocol.c
	$(CC) $(CFLAGS) $(INC) -I$(@D) -c $< -o $@

build-asan/%-protocol.o: build-asan/%-protocol.c
	$(CC) $(ASAN_CFLAGS) $(INC) -I$(@D) -c $< -o $@

clean:
	rm -rf build build-lib build-asan bin

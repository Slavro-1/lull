CXX      ?= g++
MOC      ?= $(shell command -v /usr/lib/qt6/libexec/moc || command -v /usr/lib64/qt6/libexec/moc || command -v /usr/lib/qt6/moc || command -v moc-qt6 || command -v moc)
QSB      ?= $(shell command -v /usr/lib/qt6/bin/qsb || command -v /usr/lib64/qt6/bin/qsb || command -v qsb-qt6 || command -v qsb)

QT_PKGS  := Qt6Core Qt6Gui Qt6OpenGL Qt6Qml Qt6Quick Qt6Network Qt6DBus Qt6Concurrent
QT_INC   := $(shell pkg-config --cflags $(QT_PKGS))
QT_LIBS  := $(shell pkg-config --libs $(QT_PKGS))

CXXFLAGS := -std=c++20 -O2 -Wall -Wextra -Wno-unused-parameter -fPIC $(QT_INC) -I../engine/src
LDFLAGS  := $(QT_LIBS) -L../engine/bin -llull_engine -lGL -Wl,-rpath,'$$ORIGIN/../../engine/bin'

TARGET   := bin/lull-studio
OBJS     := build/MediaService.o build/moc_MediaService.o build/main.o build/LullCanvasItem.o build/SpringSolver.o build/StudioMetadata.o build/StudioController.o \
            build/moc_LullCanvasItem.o build/moc_SpringSolver.o build/moc_StudioController.o
QSBS     := shaders/kawase_blur.frag.qsb shaders/liquid_glass.frag.qsb shaders/rounded_card.frag.qsb

.PHONY: all clean

all: $(QSBS) $(TARGET)

$(TARGET): $(OBJS)
	@mkdir -p bin
	$(CXX) -o $@ $(OBJS) $(LDFLAGS)

build/%.o: src/%.cpp src/LullCanvasItem.h src/SpringSolver.h src/StudioMetadata.h src/StudioController.h src/MediaService.h
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/moc_%.cpp: src/%.h
	@mkdir -p build
	$(MOC) $< -o $@

build/moc_%.o: build/moc_%.cpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -c $< -o $@

# Match Qt Quick’s built-in vertex shader varyings on desktop GL.
shaders/%.frag.qsb: shaders/%.frag Makefile
	$(QSB) --glsl "100 es,120,150,330" --hlsl 50 --msl 12 -o $@ $<

clean:
	rm -rf build bin shaders/*.qsb

CXX ?= clang++
WIN_CXX ?= x86_64-w64-mingw32-g++
CXXFLAGS ?= -O2 -std=c++17 -Wall -Wextra -DIGXC_USE_SDL3 -I..

SDL3_DIR ?= ../../SDL
SDL3_UNIX ?= $(SDL3_DIR)/dist-unix
SDL3_WIN ?= $(SDL3_DIR)/dist-win

UNIX_CFLAGS = -I$(SDL3_UNIX)/include
UNIX_LDFLAGS = -L$(SDL3_UNIX)/lib -Wl,-rpath,$(SDL3_UNIX)/lib -lSDL3 \
	-lavformat -lavcodec -lswscale -lswresample -lavutil -lX11 -lm -lpthread -ldl

WIN_CFLAGS = -I$(SDL3_WIN)/include
WIN_LDFLAGS = -L$(SDL3_WIN)/lib -static -lSDL3 -luser32 -lgdi32 -lwinmm \
	-limm32 -lole32 -loleaut32 -lversion -luuid -ladvapi32 -lhid -lsetupapi -lshell32

TARGET = iGxC
WIN_TARGET = iGxC.exe
SRCS = main.cpp media.cpp ../igxc_format.cpp ../window_sdl.cpp
HEADERS = ../common.hpp ../stb_image.h ../stb_image_write.h ../nanosvg.h ../nanosvgrast.h

PREFIX ?= /usr/local
BINDIR = $(PREFIX)/bin

all: $(TARGET)

$(TARGET): $(SRCS) $(HEADERS)
	$(CXX) $(CXXFLAGS) $(UNIX_CFLAGS) $(SRCS) -o $(TARGET) $(UNIX_LDFLAGS)

win: $(WIN_TARGET)

$(WIN_TARGET): $(SRCS) $(HEADERS)
	$(WIN_CXX) $(CXXFLAGS) $(WIN_CFLAGS) $(SRCS) -o $(WIN_TARGET) $(WIN_LDFLAGS)

install: $(TARGET)
	install -d $(BINDIR)
	install -m 755 $(TARGET) $(BINDIR)/$(TARGET)

clean:
	rm -f $(TARGET) $(WIN_TARGET)

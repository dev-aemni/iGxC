CXX ?= clang++
WIN_CXX ?= x86_64-w64-mingw32-g++
CXXFLAGS ?= -O2 -std=c++17 -Wall -Wextra
LDFLAGS ?= -lX11 -lXext -lXfixes -lavformat -lavcodec -lswscale -lswresample -lavutil -lSDL2 -lm -lpthread
WIN_LDFLAGS ?= -static -lgdi32 -luser32

SDL3_DIR ?= ../SDL
SDL3_WIN_LIB ?= $(SDL3_DIR)/build-win
SDL3_WIN_LDFLAGS ?= -I$(SDL3_DIR)/include -L$(SDL3_WIN_LIB) -DIGXC_USE_SDL3 -static \
	-lSDL3 -luser32 -lgdi32 -lwinmm -limm32 -lole32 -loleaut32 -lversion -luuid -ladvapi32 -lhid -lsetupapi -lshell32

TARGET = igxc
WIN_TARGET = igxc.exe
WIN_SDL_TARGET = igxc-sdl.exe
SRCS = main.cpp media.cpp igxc_format.cpp window_x11.cpp window_sdl.cpp
WIN_SRCS = main.cpp media.cpp igxc_format.cpp window_win32.cpp
WIN_SDL_SRCS = main.cpp media.cpp igxc_format.cpp window_win32.cpp window_sdl.cpp
HEADERS = common.hpp stb_image.h stb_image_write.h nanosvg.h nanosvgrast.h

PREFIX ?= /usr/local
BINDIR = $(PREFIX)/bin

all: $(TARGET)

$(TARGET): $(SRCS) $(HEADERS)
	$(CXX) $(CXXFLAGS) $(SRCS) -o $(TARGET) $(LDFLAGS)

win: $(WIN_TARGET)

$(WIN_TARGET): $(WIN_SRCS) $(HEADERS)
	$(WIN_CXX) $(CXXFLAGS) -DNO_SDL_BACKEND $(WIN_SRCS) -o $(WIN_TARGET) $(WIN_LDFLAGS)

win-sdl: $(WIN_SDL_TARGET)

$(WIN_SDL_TARGET): $(WIN_SDL_SRCS) $(HEADERS)
	$(WIN_CXX) $(CXXFLAGS) $(WIN_SDL_SRCS) -o $(WIN_SDL_TARGET) $(SDL3_WIN_LDFLAGS)

install: $(TARGET)
	install -d $(BINDIR)
	install -m 755 $(TARGET) $(BINDIR)/$(TARGET)
	@if [ -f igxc.sh ]; then install -m 755 igxc.sh $(BINDIR)/igxc-open; fi

clean:
	rm -f $(TARGET) $(WIN_TARGET) $(WIN_SDL_TARGET)

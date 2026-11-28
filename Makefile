CXX ?= clang++
WIN_CXX ?= x86_64-w64-mingw32-g++
CXXFLAGS ?= -O2 -std=c++17 -Wall -Wextra
LDFLAGS ?= -lX11 -lXext -lXfixes -lavformat -lavcodec -lswscale -lswresample -lavutil -lSDL2 -lm -lpthread
WIN_LDFLAGS ?= -static -lgdi32 -luser32

TARGET = igxc
WIN_TARGET = igxc.exe
SRCS = main.cpp media.cpp igxc_format.cpp window_x11.cpp
WIN_SRCS = main.cpp media.cpp igxc_format.cpp window_win32.cpp
HEADERS = common.hpp stb_image.h nanosvg.h nanosvgrast.h stb_image_write.h

PREFIX ?= /usr/local
BINDIR = $(PREFIX)/bin

all: $(TARGET)

$(TARGET): $(SRCS) $(HEADERS)
	$(CXX) $(CXXFLAGS) $(SRCS) -o $(TARGET) $(LDFLAGS)

win: $(WIN_TARGET)

$(WIN_TARGET): $(WIN_SRCS) $(HEADERS)
	$(WIN_CXX) $(CXXFLAGS) $(WIN_SRCS) -o $(WIN_TARGET) $(WIN_LDFLAGS)

install: $(TARGET)
	install -d $(BINDIR)
	install -m 755 $(TARGET) $(BINDIR)/$(TARGET)
	@if [ -f igxc.sh ]; then install -m 755 igxc.sh $(BINDIR)/igxc-open; fi

clean:
	rm -f $(TARGET) $(WIN_TARGET)

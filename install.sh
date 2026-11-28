#!/usr/bin/env sh
set -eu

SCRIPT_DIR="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
cd "$SCRIPT_DIR"

if [ -d "/data/data/com.termux" ]; then
    echo "Installing dependencies for Termux..."
    pkg update
    pkg upgrade -y
    pkg install -y clang make libx11 libxext libxfixes ffmpeg sdl2 curl
else
    echo "Installing dependencies for Linux..."
    if command -v apt-get >/dev/null 2>&1; then
        sudo apt-get update
        sudo apt-get install -y g++ make libx11-dev libxext-dev libxfixes-dev \
            libavformat-dev libavcodec-dev libswscale-dev libswresample-dev \
            libavutil-dev libsdl2-dev curl
    fi
fi

[ -f stb_image.h ] || curl -LO https://raw.githubusercontent.com/nothings/stb/master/stb_image.h
[ -f nanosvg.h ] || curl -LO https://raw.githubusercontent.com/memononen/nanosvg/master/src/nanosvg.h
[ -f nanosvgrast.h ] || curl -LO https://raw.githubusercontent.com/memononen/nanosvg/master/src/nanosvgrast.h
[ -f stb_image_write.h ] || curl -LO https://raw.githubusercontent.com/nothings/stb/master/stb_image_write.h

make clean && make

if [ -d "/data/data/com.termux" ]; then
    make install
else
    sudo make install CXX=g++
fi

chmod +x igxc.sh
echo "Installed! Run 'igxc --help' (or 'igxc-open' on Termux:X11)."

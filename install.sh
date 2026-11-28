#!/usr/bin/env sh
set -eu

REPO_URL="https://github.com/dev-aemni/iGxC.git"
ZIP_URL="https://github.com/dev-aemni/iGxC/archive/refs/heads/master.tar.gz"
INSTALL_DIR="$HOME/programs/iGxC"

if [ -f "Makefile" ] && [ -f "main.cpp" ]; then
    INSTALL_DIR="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
    cd "$INSTALL_DIR"
else
    mkdir -p "$HOME/programs"
    if [ -d "$INSTALL_DIR/.git" ] && command -v git >/dev/null 2>&1; then
        git -C "$INSTALL_DIR" pull --rebase origin master || true
    elif command -v git >/dev/null 2>&1; then
        git clone "$REPO_URL" "$INSTALL_DIR"
    else
        mkdir -p "$INSTALL_DIR"
        curl -fsSL "$ZIP_URL" | tar -xz -C "$INSTALL_DIR" --strip-components=1
    fi
    cd "$INSTALL_DIR"
fi

# Ensure samples/ folder is present
if [ ! -d "$INSTALL_DIR/samples" ]; then
    TMP_TAR="$(mktemp)"
    TMP_DIR="$(mktemp -d)"
    curl -fsSL "$ZIP_URL" -o "$TMP_TAR"
    tar -xzf "$TMP_TAR" -C "$TMP_DIR" --strip-components=1
    if [ -d "$TMP_DIR/samples" ]; then
        cp -r "$TMP_DIR/samples" "$INSTALL_DIR/samples"
    fi
    rm -rf "$TMP_TAR" "$TMP_DIR"
fi

if [ -d "/data/data/com.termux" ]; then
    echo "Installing dependencies for Termux..."
    pkg update
    pkg upgrade -y
    pkg install -y clang make libx11 libxext libxfixes ffmpeg sdl2 curl
    BIN_DIR="$PREFIX/bin"
else
    echo "Installing dependencies for Linux..."
    if command -v apt-get >/dev/null 2>&1; then
        sudo apt-get update
        sudo apt-get install -y g++ make libx11-dev libxext-dev libxfixes-dev \
            libavformat-dev libavcodec-dev libswscale-dev libswresample-dev \
            libavutil-dev libsdl2-dev curl
    fi
    BIN_DIR="/usr/local/bin"
fi

[ -f stb_image.h ] || curl -LO https://raw.githubusercontent.com/nothings/stb/master/stb_image.h
[ -f stb_image_write.h ] || curl -LO https://raw.githubusercontent.com/nothings/stb/master/stb_image_write.h
[ -f nanosvg.h ] || curl -LO https://raw.githubusercontent.com/memononen/nanosvg/master/src/nanosvg.h
[ -f nanosvgrast.h ] || curl -LO https://raw.githubusercontent.com/memononen/nanosvg/master/src/nanosvgrast.h

make clean && make

if [ -d "/data/data/com.termux" ]; then
    make install
else
    sudo make install CXX=g++
fi

chmod +x "$INSTALL_DIR/igxc.sh"

# Set environment variables in shell profiles if not already present
add_env_line() {
    rc_file="$1"
    line="$2"
    [ -f "$rc_file" ] || touch "$rc_file"
    if ! grep -Fq "$line" "$rc_file" 2>/dev/null; then
        printf '\n%s\n' "$line" >> "$rc_file"
    fi
}

PATH_LINE="export PATH=\"$BIN_DIR:\$PATH\""
SAMPLES_LINE="export IGXC_SAMPLES=\"$INSTALL_DIR/samples\""

for rc in "$HOME/.bashrc" "$HOME/.profile" "$HOME/.zshrc"; do
    case ":$PATH:" in
        *":$BIN_DIR:"*) ;;
        *) add_env_line "$rc" "$PATH_LINE" ;;
    esac
    add_env_line "$rc" "$SAMPLES_LINE"
done

echo ""
echo "Installed!"
echo "  Binary  : $BIN_DIR/igxc"
echo "  Samples : $INSTALL_DIR/samples"
echo "Run 'igxc --help' (or 'igxc-open' on Termux:X11)."

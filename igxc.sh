#!/usr/bin/env sh

set -eu

# Locate igxc binary
if command -v igxc >/dev/null 2>&1; then
    IGXC_BIN="$(command -v igxc)"
elif [ -x "$HOME/programs/iGxC/igxc" ]; then
    IGXC_BIN="$HOME/programs/iGxC/igxc"
else
    echo "Error: 'igxc' binary not found. Build/install it first." >&2
    exit 1
fi

if [ "${1:-}" = "-h" ] || [ "${1:-}" = "--help" ]; then
    exec "$IGXC_BIN" "$@"
fi

export DISPLAY="${DISPLAY:-:0}"
DISP_NUM="${DISPLAY#:}"
DISP_NUM="${DISP_NUM%%.*}"

RUNTIME_TMP="${TMPDIR:-/tmp}"
PID_FILE="$RUNTIME_TMP/igxc.pid"
X11_LOG="$RUNTIME_TMP/termux-x11.log"

is_termux_x11_running() {
    if command -v pgrep >/dev/null 2>&1; then
        pgrep -f "com\.termux\.x11\.Loader|termux-x11" >/dev/null 2>&1
    else
        ps -ef 2>/dev/null | grep -E "[t]ermux-x11|[c]om\.termux\.x11\.Loader" >/dev/null 2>&1
    fi
}

# 1. Connect / start Termux:X11
if [ -d "/data/data/com.termux" ]; then
    export XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-$RUNTIME_TMP}"
    X_SOCKET="$RUNTIME_TMP/.X11-unix/X$DISP_NUM"

    if ! is_termux_x11_running; then
        if ! command -v termux-x11 >/dev/null 2>&1; then
            echo "Error: 'termux-x11' command not found." >&2
            echo "Install it in Termux with:" >&2
            echo "  pkg install x11-repo && pkg install termux-x11-nightly" >&2
            exit 1
        fi

        # Clean up stale socket if previous session crashed
        rm -f "$X_SOCKET" "$RUNTIME_TMP/.X${DISP_NUM}-lock" 2>/dev/null || true

        echo "Starting termux-x11 on :$DISP_NUM..."
        termux-x11 ":$DISP_NUM" >"$X11_LOG" 2>&1 &

        # Wait up to 5 seconds for X11 socket
        i=0
        while [ ! -S "$X_SOCKET" ] && [ "$i" -lt 50 ]; do
            sleep 0.1
            i=$((i + 1))
        done

        if [ ! -S "$X_SOCKET" ]; then
            echo "Error: termux-x11 failed to start. Log ($X11_LOG):" >&2
            cat "$X11_LOG" >&2 || true
            exit 1
        fi
    fi

    # Launch / bring Termux:X11 Android app to foreground
    if command -v am >/dev/null 2>&1; then
        am start --user 0 -n com.termux.x11/.MainActivity >/dev/null 2>&1 || \
        am start --user 0 -n com.termux.x11/com.termux.x11.MainActivity >/dev/null 2>&1 || true
    fi
fi

# 2. Stop any currently running igxc window
stop_running_igxc() {
    if [ -f "$PID_FILE" ]; then
        OLD_PID="$(cat "$PID_FILE" 2>/dev/null || true)"
        if [ -n "$OLD_PID" ] && kill -0 "$OLD_PID" 2>/dev/null; then
            kill -TERM "$OLD_PID" 2>/dev/null || true
            i=0
            while kill -0 "$OLD_PID" 2>/dev/null && [ "$i" -lt 20 ]; do
                sleep 0.05
                i=$((i + 1))
            done
            if kill -0 "$OLD_PID" 2>/dev/null; then
                kill -KILL "$OLD_PID" 2>/dev/null || true
            fi
        fi
        rm -f "$PID_FILE"
    fi

    if command -v pkill >/dev/null 2>&1; then
        pkill -TERM -x igxc 2>/dev/null || true
        sleep 0.1
        pkill -KILL -x igxc 2>/dev/null || true
    fi
}

stop_running_igxc

# If no image/args passed, X11 is now connected and old window is stopped; show usage.
if [ "$#" -eq 0 ]; then
    exec "$IGXC_BIN"
fi

# 3. Start the new igxc window
"$IGXC_BIN" "$@" </dev/null &
NEW_PID=$!
echo "$NEW_PID" > "$PID_FILE"

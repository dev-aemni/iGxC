# iGxC

A lightweight CLI tool that opens a borderless, draggable, taskbar-free floating media window for **GIF, MP4, SVG, PNG, JPG/JPE/JPEG>

Built in C++17 for **Termux:X11**, **Linux (X11)**, and **Windows**.

## Features
- **No Borders / No Taskbar:** Pure image/video window with no title bar, tabs, menus, or close/min/max buttons.
- **Draggable Anywhere:** Click and drag anywhere on the window to move it.
- **True Alpha Cutout:** Transparent PNG, GIF, and SVG files render cleanly without a background box (or set `-bg #RRGGBB`).
- **Format Support:**
  - Images: `GIF` (animated & static), `SVG`, `PNG`, `JPG/JPE/JPEG`, `BMP`, `TGA`
  - Video + Audio (Termux/Linux): `MP4`, `MKV`, `WEBM`, `MOV`, `AVI`, `WEBP`
- **Audio Off by Default:** Enable video audio with `-volume 0..100`.
- **Window & Playback Controls:** `-size`, `-keep`, `-pos`, `-corner`, `-top`, `-opacity`, `-ghost`, `-fliph`, `-flipv`, `-rot`, `-s>

## Installation (Termux)

```bash
git clone https://github.com/dev-aemni/iGxC.git ~/programs/iGxC
cd ~/programs/iGxC
./install.sh
```

## Usage

```bash
igxc path.gif -size 250x400
igxc image.png
igxc logo.svg -size 300x300 -corner br -top
igxc video.mp4 -size 400x0 -keep -volume 30
igxc anim.gif -size 100x100 -time 60
igxc a.gif b.mp4 c.png -size 250x250 -each 10
```

On Termux:X11, use `igxc-open` (via `igxc.sh`) to auto-connect Termux:X11, stop any running window, and launch the new one:

```bash
igxc-open path.gif -size 250x400
```

## Controls (Click Window First)
- **Drag (Left Mouse):** Move window
- **Scroll Wheel / `+` / `-`:** Resize window
- **`Space`:** Pause / Resume
- **`Left` / `Right`:** Step frames (images/GIF)
- **`Ctrl+C`:** Close window

## License
[MIT](LICENSE)

# iGxC

A lightweight CLI tool that opens a borderless, draggable, taskbar-free floating media window for **`.igxc`**, **GIF, MP4/MKV/WEBM/MOV/AVI, SVG, PNG, JPG/JPE/JPEG, BMP, PPM/PGM/PBM, TGA, and WEBP**.

Built in C++17 for **Termux:X11**, **Linux (X11)**, and **Windows**.

---

## Features

- **Borderless & Taskbar-Free:** Pure floating image/video window with no title bar, tabs, menus, or close/minimize/maximize buttons.
- **Draggable Anywhere:** Click and drag anywhere on the window to move it across your screen.
- **True Alpha Cutout:** Transparent PNG, GIF, and SVG files render cleanly without a background box (or set a custom backdrop with `-bg #RRGGBB`).
- **Custom `.igxc` Compiled Format:**
  - Compile any MP4, GIF, SVG, or image + all your chosen parameters and filters into a single portable `.igxc` file (`-o out.igxc`).
  - Uses a **PNG-style binary signature** (`\x89IGXC\r\n\x1a\n`) + **zlib-compressed UTF-8 XML** metadata + compressed/packed embedded media payload.
  - Run `igxc myclip.igxc` with zero extra flags and it automatically restores the saved size, position, audio volume, speed, loop, and color filters (any flags passed on the CLI override the saved settings).
  - Inspect saved XML settings anytime with `igxc myclip.igxc -info`.
- **Ratio & Zoom Control:**
  - Resize by exact pixels (`-size 250x400`), auto-aspect (`-size 250x0`), proportional fit (`-keep`), or **aspect ratio** (`-size 9:16`, `-size 16:9`).
  - Interactive zooming (`+/-` and scroll wheel) is **OFF by default** and only enabled when `-zoom` / `-zoom true` / `-zoom <scale>` is specified.
- **Audio Control:** Video audio is **OFF by default** (`-volume 0`) and can be enabled with `-volume 1..100`.
- **Color & Filter Effects:** Built-in `-brightness`, `-darkness`, `-contrast`, `-saturation`, `-hue`, `-hsv`, `-tint`, `-sepia`, `-invert`, and `-grayscale`.
- **Playlist & Live Reload:** Pass multiple files with `-each <sec>` or auto-reload on file edits with `-watch`.

---

## Supported Formats

- **Compiled Container:** `.igxc`
- **Images:** `GIF` (animated & static), `SVG`, `PNG`, `JPG`, `JPE`, `JPEG`, `BMP`, `PPM`, `PGM`, `PBM`, `TGA`, `WEBP`
- **Video + Audio (Termux / Linux via FFmpeg + SDL2):** `MP4`, `MKV`, `WEBM`, `MOV`, `AVI`

---

## Installation

### Windows (Downloads `igxc.exe` + `samples/` and sets `PATH`)
Download and double-click **`install.bat`** (or run in PowerShell):

```powershell
iwr -useb https://raw.githubusercontent.com/dev-aemni/iGxC/master/install.bat -OutFile install.bat; .\install.bat
```

After running `install.bat`, open a new terminal and run **`igxc`** directly (the installer saves it as `igxc.exe`, adds it to `PATH`, and sets `%IGXC_SAMPLES%`):

```cmd
igxc path.gif -size 250x400
igxc %IGXC_SAMPLES%\sample.gif
```

### Termux (One-line install)

```bash
git clone https://github.com/dev-aemni/iGxC.git ~/programs/iGxC
cd ~/programs/iGxC
./install.sh
```

---

## CLI Options

### Compile & Inspect `.igxc`
| Option | Description |
| :--- | :--- |
| `-o`, `-compile`, `-out <file.igxc>` | Compile input media + all current flags/filters into a compressed `.igxc` file |
| `-info` | Print the embedded XML metadata inside a `.igxc` file |

### Window, Sizing & Behavior
| Option | Description |
| :--- | :--- |
| `-size WxH \| W:H` | Resize (`250x400`), auto-fit (`250x0` / `0x400`), or ratio (`9:16`, `16:9`) |
| `-keep` | Preserve original aspect ratio inside `-size WxH` |
| `-zoom [true\|false\|N]` | Enable `+/-` & scroll-wheel zoom (OFF by default; optional initial scale `N`) |
| `-pos XxY` | Open window at coordinates `X,Y` |
| `-corner POS` | Snap to `tl`, `tr`, `bl`, `br`, or `center` |
| `-top` | Keep window always on top |
| `-opacity 0..1` | Set window opacity (default `1.0`) |
| `-ghost` | Click-through mode (mouse clicks pass underneath) |
| `-bg #RRGGBB` | Solid background color (or `transparent`, default `transparent`) |
| `-fliph` / `-flipv` | Flip horizontally / vertically |
| `-rot DEG` | Rotate `0`, `90`, `180`, or `270` degrees |

### Playback & Automation
| Option | Description |
| :--- | :--- |
| `-volume 0..100` | Video audio volume (default `0` = off) |
| `-speed MULT` | Playback speed multiplier (e.g. `1.5`, `0.5`) |
| `-loop N` | Close automatically after `N` loops (`0` = infinite) |
| `-time SEC` | Auto-close after `SEC` seconds |
| `-each SEC` | Switch playlist files every `SEC` seconds |
| `-watch` | Auto-reload window when the file changes on disk |

### Color & Filter Effects
| Option | Description |
| :--- | :--- |
| `-brightness VAL` | Brightness shift (`-1.0` to `1.0`, default `0.0`) |
| `-darkness VAL` | Darken factor (`0.0` to `1.0`, default `0.0`) |
| `-contrast VAL` | Contrast multiplier (default `1.0`) |
| `-saturation VAL` | Saturation multiplier (default `1.0`) |
| `-hue DEG` | Hue shift in degrees (`-360` to `360`) |
| `-hsv H,S,V` | Combined hue (`deg`), saturation (`mul`), value (`mul`) |
| `-tint #RRGGBB[:S]` | Color tint with optional strength `0..1` (default `0.35`) |
| `-sepia 0..1` | Sepia tone amount |
| `-invert` | Invert RGB colors |
| `-grayscale` | Shortcut for `-saturation 0` |

---

## Usage Examples

```bash
# Basic GIF / image / ratio
igxc path.gif -size 250x400
igxc image.bmp -size 9:16
igxc logo.svg -size 300x300 -corner br -top

# Enable interactive zoom + opacity + click-through
igxc pic.jpeg -zoom true -opacity 0.8 -ghost -time 20

# Play MP4 with audio at 30% and filter effects
igxc video.mp4 -size 400x0 -keep -volume 30 -contrast 1.2 -saturation 1.3 -tint #ff8800:0.2

# Compile everything into a single .igxc file and run it later with no flags
igxc video.mp4 -size 9:16 -volume 35 -brightness 0.1 -contrast 1.2 -top -o clip.igxc
igxc clip.igxc -info
igxc clip.igxc

# Playlist cycling every 10 seconds
igxc a.gif b.mp4 c.png -size 250x250 -each 10
```

On Termux:X11, use `igxc-open` (via `igxc.sh`) to auto-connect Termux:X11, stop any running window, and launch the new one:

```bash
igxc-open clip.igxc
```

---

## Controls (Click Window First)
- **Drag (Left Mouse):** Move window
- **Scroll Wheel / `+` / `-`:** Resize window *(only active when `-zoom` is enabled)*
- **`Space`:** Pause / Resume
- **`Left` / `Right`:** Step frames (images / GIFs)
- **`Ctrl+C`:** Close window

---

## License
[MIT](LICENSE)


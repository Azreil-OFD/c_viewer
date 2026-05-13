# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Build

```bash
# Debug (development on Arch Linux)
cmake -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j$(nproc)

# Release (for Raspberry Pi Zero 2 W)
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS="-march=armv8-a+crc -mtune=cortex-a53"
cmake --build build -j4

# Run (must be executed from project root — paths ./media and ./qr.png are relative)
./build/c_viewer

# Kiosk mode via Cage (Wayland compositor)
cage -- ./build/c_viewer
```

## Video transcoding

```bash
./transcode.sh              # transcode all files in media/ → *_rpi.mp4
./transcode.sh --dry-run    # preview commands without executing
./transcode.sh --res 720    # max resolution (default 720p for RPi)
```

Transcoded files get the `_rpi` suffix. Target format: H.264 Main profile, ≤720p, ≤30fps, AAC audio, MP4 container. Do transcoding on PC (Arch), not on RPi — the Pi's CPU is too weak.

## Dependencies

**Arch Linux:**
```bash
sudo pacman -S base-devel cmake pkg-config sdl2 sdl2_image mpv ffmpeg
```

**Raspberry Pi OS:**
```bash
sudo apt install git cmake build-essential pkg-config libmpv-dev libsdl2-dev libsdl2-image-dev libdrm-dev libegl1-mesa-dev libgles2-mesa-dev ffmpeg cage
```

## Architecture

Single C++17 source file (`main.cpp`). Two classes:

**`VideoScanner`** — scans `./media/` for video files (`.mp4`, `.mkv`, `.avi`, `.mov`, `.webm`, `.ts`, `.m4v`) and returns a sorted list of paths.

**`KioskPlayer`** — owns the entire lifecycle:
- `init_sdl()`: creates a fullscreen SDL2 window with OpenGL ES 2.0 context (ES 2.0 specifically for RPi compatibility). Sets `SDL_HINT_VIDEODRIVER=wayland,x11`. Vsync enabled.
- `init_qr()`: loads `./qr.png` via SDL2_image, converts to ARGB8888. Rescaling happens lazily in `update_qr_overlay()` when the framebuffer size changes.
- `init_mpv()`: creates an mpv instance with `vo=libmpv`, `hwdec=auto`, no OSD/OSC. Loads all videos as a playlist. Registers a custom SDL event (`wakeup_event`) as the mpv render update callback.
- `handle_events()`: `SDL_WaitEventTimeout(16ms)` loop; `Q`/`Escape` exits. Custom wakeup event sets `needs_render = true`.
- `render_frame()`: renders mpv via `mpv_render_context_render()` to FBO 0 with `flip_y=1` (required on RPi KMS/DRM to prevent upside-down output), then `SDL_GL_SwapWindow()`.
- `update_qr_overlay()`: uses mpv's `overlay-add` command with a raw pixel buffer pointer — the QR image is rescaled to 20% of screen height and placed in the top-right corner with 20px margin. Only re-scales when resolution changes.

**QR overlay mechanism**: mpv's `overlay-add` command takes a raw memory address (`&<ptr>`) of a pixel buffer. The buffer must stay alive while the overlay is shown — it's owned by `scaled_qr` SDL surface.

## Target platform notes

- Primary target: **Raspberry Pi Zero 2 W** (ARM64, ~500 MB RAM, VideoCore IV GPU)
- Production display stack: **Cage** (minimal Wayland kiosk compositor) → c_viewer
- `flip_y=1` in `render_frame()` is required for RPi KMS/DRM — do not remove
- OpenGL ES 2.0 (not desktop GL) — required for RPi
- Hardware decode: `hwdec=auto`; if it fails, force `v4l2m2m-copy` in `init_mpv()`
- Single video → `loop-file=inf`; multiple videos → `loop-playlist=inf`
- Must run from project root so `./media/` and `./qr.png` resolve correctly

## systemd autostart (RPi)

Service file location: `/etc/systemd/system/c_viewer.service`  
Working directory must be `/home/pi/c_viewer`.  
Key env vars: `XDG_RUNTIME_DIR=/run/user/1000`, `WLR_BACKENDS=drm`, `WLR_DRM_DEVICES=/dev/dri/card0`.

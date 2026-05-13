# AGENTS.md

This file provides guidance to AI coding agents (Codex, Copilot, Cursor, etc.) when working in this repository.

## Project overview

**c_viewer** — a C++17 kiosk video player for Raspberry Pi Zero 2 W.
Stack: libmpv (video decode) + SDL2 (window/GL) + OpenGL ES 2.0.
Production setup: bare TTY → Cage (Wayland kiosk compositor) → c_viewer.

Two content sources are supported:
- **Bundle mode** — a single `bundle.bin` (CVBF format) containing videos + QR image. Detected automatically at startup if the file exists next to the binary.
- **Directory mode** — fallback: video files from `./media/`, QR from `./qr.png`.

## Build

```bash
# Development (Arch Linux, x86_64)
cmake -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j$(nproc)

# Production (Raspberry Pi Zero 2 W, ARM64)
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS="-march=armv8-a+crc -mtune=cortex-a53"
cmake --build build -j4

# Run from project root (paths ./media, ./qr.png, ./bundle.bin are relative)
./build/c_viewer

# Kiosk mode
cage -- ./build/c_viewer
```

There is no test suite and no linter. The only correctness signal is a clean build with `-Wall -Wextra`.

## Source layout

```
main.cpp                  — entry point; bundle.bin detection → mode selection
src/
  config.h                — all compile-time constants (inline constexpr)
  utils.h                 — die() fatal exit helper
  video_scanner.h         — header-only: scans ./media/ and returns sorted paths
  bundle.h                — CVBF binary format structs (packed, with static_assert)
  bundle_reader.h/.cpp    — BundleReader: mmap-based reader + mpv stream protocol
  kiosk_player.h/.cpp     — KioskPlayer: full app lifecycle (SDL2 + mpv + QR)
docs/
  architecture.md         — render loop, init/cleanup order, platform constraints
  bundle-format.md        — CVBF spec + Python packer example
  qr-overlay.md           — QR overlay mechanism and resize handling
```

## Architecture

### Startup logic (main.cpp)

```
if bundle.bin exists → BundleReader("bundle.bin") → KioskPlayer(bundle)
else                 → video_scanner::collect("media/") → KioskPlayer(videos)
```

### KioskPlayer init order

```
KioskPlayer(...)
  ├── init_sdl()   SDL_Init → window → GL ES 2.0 context → vsync → cursor hidden
  ├── init_qr()    IMG_Init → load QR surface → convert to ARGB8888
  └── init_mpv()   mpv_create → mpv_initialize → [bundle_->register_protocol()]
                   → mpv_render_context_create → SDL_RegisterEvents → load playlist
```

### Cleanup order (must not be reordered)

```
cleanup()
  ├── overlay-remove (mpv command)   ← before freeing the pixel buffer
  ├── SDL_FreeSurface(scaled_qr)
  ├── SDL_FreeSurface(raw_qr)
  ├── mpv_render_context_free()      ← must precede mpv_destroy
  ├── mpv_destroy()
  ├── IMG_Quit()
  ├── SDL_GL_DeleteContext()
  ├── SDL_DestroyWindow()
  └── SDL_Quit()
```

Violating this order causes use-after-free (mpv keeps a raw pixel pointer for the overlay).

### BundleReader

Opens the bundle file with `mmap(MAP_PRIVATE | PROT_READ)` — no heap copy of video data.
Registers a custom mpv stream protocol `cvbin://` via `mpv_stream_cb_add_ro`.
Videos are addressed as `cvbin://0`, `cvbin://1`, … sorted alphabetically by `name` field.

### QR overlay

mpv `overlay-add` receives a raw memory address of an ARGB8888 pixel buffer.
The buffer is owned by `scaled_qr` (SDL_Surface). It must not be freed while the overlay is active.
Re-scaling happens only when framebuffer dimensions change (`last_w / last_h` updated only after a successful blit).

## Hard constraints — do not change without understanding why

| Constraint | Reason |
|---|---|
| `OpenGL ES 2.0` | RPi VideoCore IV has no desktop OpenGL support |
| `flip_y = 1` in `render_frame()` | RPi KMS/DRM renders the framebuffer inverted; this flag corrects it. **Do not remove.** |
| `INITIAL_WIN_W/H = 1920×1080` | Wayland requires explicit window dimensions before fullscreen mapping |
| `hwdec = auto` | Enables V4L2/M2M on RPi, VAAPI/NVDEC on x86 automatically |
| `cache = no` | RPi Zero 2 W has ~500 MB total RAM; mpv cache would exhaust it |
| `loop-file = inf` (single) / `loop-playlist = inf` (multiple) | Separate options control per-file and playlist looping |
| H.264 Main profile ≤ 720p ≤ 30 fps | VideoCore IV hardware decoder limit — High profile or 1080p falls back to CPU |
| Run from project root | `./media/`, `./qr.png`, `./bundle.bin` are relative paths |

## CVBF bundle format (brief)

Little-endian binary. Header (16 bytes) + entry table (88 bytes × N) + data blobs.

```
Header: magic "CVBF" | version=1 | entry_count | _reserved
Entry:  type(1B) | _reserved(7B) | offset(8B) | size(8B) | name[64]
```

`type 0` = video, `type 1` = QR (at most one).
Videos are sorted by `name` at load time — use numeric prefixes (`001_intro.mp4`) to control order.
Full spec and Python packer: `docs/bundle-format.md`.

## Constants

All magic values live in `src/config.h`. Do not inline literals in `.cpp` files.

```cpp
inline constexpr const char* MEDIA_DIR        = "media";
inline constexpr const char* QR_PATH          = "qr.png";
inline constexpr int         QR_MARGIN        = 20;    // px from screen edge
inline constexpr float       QR_SCALE         = 0.20f; // fraction of screen height
inline constexpr int         INITIAL_WIN_W    = 1920;
inline constexpr int         INITIAL_WIN_H    = 1080;
inline constexpr int         EVENT_TIMEOUT_MS = 16;
```

## Code conventions

- C++17, no third-party libraries beyond SDL2, SDL2_image, libmpv.
- Headers use `#pragma once`. Constants in headers are `inline constexpr` (ODR-safe).
- RAII resource release via the `release<T>(ptr, deleter)` template in `kiosk_player.cpp`.
- No comments except where the WHY is non-obvious — rationale lives in `docs/`.
- No exceptions in application code; fatal errors call `die()` from `utils.h`.

## Dependencies

**Arch Linux:**
```bash
sudo pacman -S base-devel cmake pkg-config sdl2 sdl2_image mpv ffmpeg
```

**Raspberry Pi OS (Bookworm):**
```bash
sudo apt install git cmake build-essential pkg-config \
    libmpv-dev libsdl2-dev libsdl2-image-dev \
    libdrm-dev libegl1-mesa-dev libgles2-mesa-dev ffmpeg cage
```

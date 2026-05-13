# Architecture

## File structure

```
c_viewer/
├── main.cpp                  — entry point; mode selection
├── src/
│   ├── config.h              — compile-time constants (inline constexpr)
│   ├── utils.h               — die() fatal exit helper
│   ├── video_scanner.h       — header-only: scans ./media/, returns sorted paths
│   ├── bundle.h              — CVBF binary format structs (#pragma pack, static_assert)
│   ├── bundle_reader.h/.cpp  — BundleReader: mmap reader + mpv stream protocol
│   ├── kiosk_player.h        — KioskPlayer class declaration
│   └── kiosk_player.cpp      — KioskPlayer implementation
├── docs/                     — design documents
├── media/                    — video files (H.264 .mp4)
├── qr.png                    — QR code image for overlay (fallback)
├── bundle.bin                — CVBF bundle (optional, takes priority over media/)
└── transcode.sh              — video preparation script for RPi
```

## Content modes

`main.cpp` selects the content source at startup:

```
if ./bundle.bin exists
  → BundleReader("bundle.bin")
  → KioskPlayer(bundle)          — videos + QR from bundle
else
  → video_scanner::collect("media/")
  → KioskPlayer(videos)          — videos from media/, QR from qr.png
```

Both paths share the same `KioskPlayer` render loop; only content loading differs.

## Modules

### `video_scanner` (namespace, header-only)

Scans a directory and returns a sorted list of video file paths.
Recognised extensions: `.mp4 .mkv .avi .mov .webm .ts .m4v`.
Uses `std::filesystem::directory_iterator`; `filesystem_error` is caught and logged as a warning.

### `BundleReader`

Opens a CVBF file with `mmap(MAP_PRIVATE | PROT_READ)` — no heap copy of video data.
Parses the entry table in `parse()`, sorts videos alphabetically by `name` field.
Registers a custom mpv stream protocol `cvbin://` via `mpv_stream_cb_add_ro`.
Each video is addressed as `cvbin://0`, `cvbin://1`, …

`load_qr()` returns a caller-owned `SDL_Surface*` decoded from the embedded PNG/JPEG blob
using `SDL_RWFromMem` + `IMG_Load_RW`.

### `KioskPlayer`

Owns the full application lifecycle: SDL2 window, OpenGL ES context, mpv instance,
raw and scaled QR surfaces. Non-copyable. Two constructors — file list or bundle.

Public interface is `run()`, which blocks until exit.

## Initialisation order

```
KioskPlayer(videos | bundle)
  ├── init_sdl()
  │     SDL_Init → SDL_CreateWindow (1920×1080, fullscreen, OpenGL)
  │     SDL_GL_CreateContext (ES 2.0) → SDL_GL_MakeCurrent → vsync → cursor hidden
  ├── init_qr()
  │     IMG_Init(PNG)
  │     bundle mode  → bundle_->load_qr()
  │     file mode    → IMG_Load(QR_PATH) → SDL_ConvertSurfaceFormat(ARGB8888)
  └── init_mpv()
        mpv_create → set options → mpv_initialize
        bundle mode → bundle_->register_protocol(mpv)
        mpv_render_context_create (OpenGL)
        SDL_RegisterEvents(1)  → wakeup_event
        mpv_render_context_set_update_callback → push wakeup_event
        loadfile videos[0] replace, videos[1..N] append
```

## Render loop

```
run()
  └── while (running)
        ├── handle_events()                    SDL_WaitEventTimeout(16 ms)
        │     SDL_QUIT / Q / Escape → running = false
        │     wakeup_event          → needs_render = true
        │
        └── if needs_render → render_frame()
              ├── SDL_GL_GetDrawableSize        — get current FBO dimensions
              ├── update_qr_overlay(w, h)       — rescale QR if size changed, issue overlay-add
              ├── mpv_render_context_render()   — render video frame to FBO 0
              └── SDL_GL_SwapWindow()
```

mpv's wakeup callback runs on an internal mpv thread.
It pushes `wakeup_event` into the SDL event queue.
The main thread picks it up in `handle_events()` and sets `needs_render = true`.

## Cleanup order

Reverse of initialisation; the overlay pointer must be deregistered before the buffer is freed:

```
cleanup()
  ├── overlay-remove (mpv command)   ← before SDL_FreeSurface(scaled_qr)
  ├── SDL_FreeSurface(scaled_qr)
  ├── SDL_FreeSurface(raw_qr)
  ├── mpv_render_context_free()      ← must precede mpv_destroy
  ├── mpv_destroy()
  ├── IMG_Quit()
  ├── SDL_GL_DeleteContext()
  ├── SDL_DestroyWindow()
  └── SDL_Quit()
```

## Platform constraints

| Constraint | Reason |
|---|---|
| OpenGL ES 2.0 | RPi VideoCore IV supports only OpenGL ES, not desktop GL |
| `flip_y = 1` in `render_frame()` | RPi KMS/DRM renders the framebuffer inverted; this flag corrects it — **do not remove** |
| Initial window size 1920×1080 | Wayland requires explicit dimensions before mapping the surface fullscreen |
| `hwdec = auto` | Enables V4L2/M2M on RPi, VAAPI/NVDEC on x86 automatically |
| `cache = no` | RPi Zero 2 W has ~500 MB total RAM; mpv's read-ahead cache would exhaust it |
| `loop-file` vs `loop-playlist` | These are separate mpv options; a single file must use `loop-file`, not `loop-playlist` |
| H.264 Main profile ≤ 720p ≤ 30 fps | VideoCore IV hardware decoder limit — High profile or 1080p falls back to CPU decode |
| Run from project root | `./media/`, `./qr.png`, `./bundle.bin` are relative paths resolved at runtime |

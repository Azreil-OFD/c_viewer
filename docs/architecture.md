# Architecture

## File structure

```
c_viewer/
├── main.cpp
├── src/
│   ├── config.h          — compile-time constants
│   ├── utils.h           — die() fatal exit helper
│   ├── video_scanner.h   — media directory scanner (header-only)
│   ├── kiosk_player.h    — KioskPlayer class declaration
│   └── kiosk_player.cpp  — KioskPlayer implementation
├── docs/
│   ├── architecture.md   — this file
│   └── qr-overlay.md     — QR overlay mechanism
├── media/                — video files (H.264 .mp4)
├── qr.png                — QR code image for overlay
└── transcode.sh          — video preparation script for RPi
```

## Classes and modules

### `video_scanner` (namespace)

Scans a directory and returns a sorted list of video file paths. Recognises extensions: `.mp4 .mkv .avi .mov .webm .ts .m4v`. Uses `std::filesystem::directory_iterator`; exceptions from permission errors are caught and logged as warnings.

### `KioskPlayer`

Owns the full application lifecycle: SDL2 window, OpenGL ES context, mpv instance, and QR surfaces. Non-copyable. Constructor initialises all three subsystems in order; destructor calls `cleanup()`.

Public interface is minimal — `run()` blocks until the user exits.

## Initialisation order

```
KioskPlayer(videos)
  ├── init_sdl()   — SDL_Init → SDL_CreateWindow → SDL_GL_CreateContext
  │                  OpenGL ES 2.0, vsync on, cursor hidden
  ├── init_qr()    — IMG_Init → IMG_Load → SDL_ConvertSurfaceFormat (ARGB8888)
  └── init_mpv()   — mpv_create → mpv_initialize → mpv_render_context_create
                     → SDL_RegisterEvents → load playlist
```

## Render loop

```
run()
  └── while (running)
        ├── handle_events()
        │     SDL_WaitEventTimeout(16 ms)
        │       SDL_QUIT / Q / Escape  → running = false
        │       wakeup_event           → needs_render = true
        │
        └── if needs_render → render_frame()
              ├── update_qr_overlay()   — rescale QR on resize, issue overlay-add
              ├── mpv_render_context_render()
              └── SDL_GL_SwapWindow()
```

mpv calls the wakeup callback from its internal thread when a new video frame is ready. The callback pushes a custom SDL event (`wakeup_event`), which the main thread processes in `handle_events()`.

## Cleanup order

Reverse of initialisation; overlay must be removed before its pixel buffer is freed:

```
cleanup()
  ├── overlay-remove (mpv command)
  ├── SDL_FreeSurface(scaled_qr)
  ├── SDL_FreeSurface(raw_qr)
  ├── mpv_render_context_free()   — must precede mpv_destroy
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
| `flip_y = 1` in render params | RPi KMS/DRM driver renders framebuffer inverted; this flag corrects it |
| Initial window size 1920×1080 | Wayland requires an explicit size before mapping the window fullscreen |
| `hwdec = auto` | Enables V4L2/M2M on RPi, VAAPI/NVDEC on x86 automatically |
| `cache = no` | Avoids buffering overhead; RPi Zero 2 W has ~500 MB total RAM |
| `loop-file` vs `loop-playlist` | Single file loops itself; multiple files loop through the playlist |
| H.264 Main profile ≤ 720p ≤ 30 fps | Hardware decoder limit on VideoCore IV (High profile or 1080p drops to CPU decode) |

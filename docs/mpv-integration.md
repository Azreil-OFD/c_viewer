# mpv integration

## API layers used

| Layer | Header | Purpose |
|---|---|---|
| Client API | `<mpv/client.h>` | Create/configure mpv instance, send commands, set options |
| Render API | `<mpv/render_gl.h>` | OpenGL rendering via `mpv_render_context` |
| Stream callback | `<mpv/stream_cb.h>` | Custom URI protocol for in-memory video streams |

## Initialisation sequence

```cpp
mpv = mpv_create();
// set all options before mpv_initialize
mpv_set_option_string(mpv, "vo", "libmpv");  // mandatory for render API
mpv_initialize(mpv);

// register custom stream protocol (bundle mode only)
mpv_stream_cb_add_ro(mpv, "cvbin", this, &BundleReader::open_cb);

// create OpenGL render context
mpv_opengl_init_params gl_init = { .get_proc_address = get_proc_address };
mpv_render_param params[] = {
    { MPV_RENDER_PARAM_API_TYPE,           MPV_RENDER_API_TYPE_OPENGL },
    { MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &gl_init },
    { MPV_RENDER_PARAM_INVALID,            nullptr },
};
mpv_render_context_create(&mpv_gl, mpv, params);
```

`vo=libmpv` must be set before `mpv_initialize`. The render context is separate from
the mpv handle and must be destroyed before the handle.

## Wakeup mechanism

mpv uses a background thread for decoding. When a new frame is ready to display,
it calls the update callback registered via `mpv_render_context_set_update_callback`.

The callback must be async-signal-safe (no heap alloc, no locks). The pattern used here:

```cpp
// register a custom SDL event slot
wakeup_event = SDL_RegisterEvents(1);

// callback runs on mpv's internal thread
mpv_render_context_set_update_callback(mpv_gl, [](void* ctx) {
    SDL_Event ev;
    SDL_zero(ev);
    ev.type = *static_cast<Uint32*>(ctx);
    SDL_PushEvent(&ev);
}, &wakeup_event);
```

`SDL_PushEvent` is thread-safe. The main thread receives the event in `SDL_WaitEventTimeout`
and sets `needs_render = true`.

## Render call

```cpp
mpv_opengl_fbo fbo = {};
SDL_GL_GetDrawableSize(window, &fbo.w, &fbo.h);
// fbo.fbo = 0 (default framebuffer), fbo.internal_format = 0 (auto)

int flip_y = 1;
mpv_render_param render_params[] = {
    { MPV_RENDER_PARAM_OPENGL_FBO, &fbo      },
    { MPV_RENDER_PARAM_FLIP_Y,     &flip_y   },
    { MPV_RENDER_PARAM_INVALID,    nullptr   },
};
mpv_render_context_render(mpv_gl, render_params);
```

`flip_y = 1` is mandatory on RPi KMS/DRM. On x86 it is a no-op for correctly oriented output,
so it is safe to keep unconditionally.

## Custom stream protocol (bundle mode)

```
URI: cvbin://0, cvbin://1, …
```

`BundleReader::open_cb` is called by mpv when it opens a `cvbin://` URI.
It allocates a heap `StreamCtx` (holds `data`, `size`, `pos`) and populates `mpv_stream_cb_info`:

| Callback | Behaviour |
|---|---|
| `read_fn` | `memcpy` from mmap region, advances `pos` |
| `seek_fn` | sets `pos`, validates bounds, returns new pos or `MPV_ERROR_GENERIC` |
| `size_fn` | returns `size` field |
| `close_fn` | `delete`s `StreamCtx` |

`data` points into the mmap region of the bundle file. The `BundleReader` object
(and therefore the mmap) must outlive the `KioskPlayer` — guaranteed by declaration order in `main`.

## Playlist loading

```cpp
const char* load_cmd[] = {"loadfile", videos_[0].c_str(), "replace", nullptr};
mpv_command(mpv, load_cmd);
for (size_t i = 1; i < videos_.size(); ++i) {
    const char* cmd[] = {"loadfile", videos_[i].c_str(), "append", nullptr};
    mpv_command(mpv, cmd);
}
```

Videos are pre-sorted by the caller (alphabetically by `name` in bundle mode,
by filesystem path in directory mode) before being loaded.

## mpv options summary

| Option | Value | Reason |
|---|---|---|
| `vo` | `libmpv` | Required for render API |
| `hwdec` | `auto` | V4L2/M2M on RPi, VAAPI/NVDEC on x86 |
| `loop-file` | `inf` / `no` | Per-file loop for single-video playlists |
| `loop-playlist` | `no` / `inf` | Playlist loop for multi-video playlists |
| `cache` | `no` | Prevent RAM exhaustion on RPi (~500 MB total) |
| `audio-display` | `no` | Don't render album art as video |
| `osc` | `no` | Disable on-screen controller |
| `osd-level` | `0` | Disable all OSD text |
| `log-level` | `info` | Visible in terminal for debugging |
| `terminal` | `yes` | Enable terminal log output |
| `gpu-context` | `auto` | Let mpv pick the GL context provider |

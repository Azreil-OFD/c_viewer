# QR overlay

## How it works

mpv's `overlay-add` command renders a raw pixel buffer directly on top of the video output, without involving SDL's renderer or any compositing layer.

```
raw_qr (SDL_Surface, ARGB8888)
  │  loaded once at startup from qr.png
  │
  ▼ SDL_BlitScaled  (on each screen resize)
scaled_qr (SDL_Surface, ARGB8888)
  │  20% of screen height, aspect-ratio preserved
  │
  ▼ overlay-add (mpv command)
mpv render context
  │  reads pixel data at render time
  ▼
framebuffer
```

## overlay-add command

```
overlay-add <id> <x> <y> <&address> <offset> <fmt> <w> <h> <stride>
```

| Field | Value | Notes |
|---|---|---|
| `id` | `"1"` | overlay slot number |
| `x`, `y` | top-right corner | `fbo_w - dst_w - QR_MARGIN`, `QR_MARGIN` |
| `&address` | `"&<decimal>"` | raw pointer to `scaled_qr->pixels` as signed decimal |
| `offset` | `"0"` | byte offset into the buffer |
| `fmt` | `"bgra"` | SDL ARGB8888 is BGRA in memory on little-endian |
| `w`, `h` | scaled dimensions | |
| `stride` | `scaled_qr->pitch` | bytes per row including any SDL padding |

The `&` prefix tells mpv the value is a memory address, not a file path.

## Resize handling

`scaled_qr` is rebuilt only when the framebuffer dimensions change. `last_w` and `last_h` cache the dimensions of the currently active overlay.

`last_w`/`last_h` are updated **only after a successful blit** so that a failed allocation or blit attempt is retried on the next resize event rather than silently skipping.

Failure paths:
- `SDL_CreateRGBSurfaceWithFormat` fails → `overlay-remove` issued, `last_w/last_h` unchanged (retry next resize)
- `SDL_BlitScaled` fails → surface freed, `overlay-remove` issued, `last_w/last_h` unchanged (retry next resize)

## Pixel buffer ownership and lifetime

`scaled_qr` owns the pixel buffer. mpv holds a raw pointer to `scaled_qr->pixels` after each `overlay-add` call.

The buffer remains valid from `overlay-add` until the next `SDL_FreeSurface(scaled_qr)`. Because `update_qr_overlay` and `mpv_render_context_render` execute sequentially within the same call to `render_frame`, there is no concurrency hazard.

Before any `SDL_FreeSurface(scaled_qr)` call — whether during resize or during shutdown — `overlay-remove` is always issued first to deregister the stale pointer from mpv.

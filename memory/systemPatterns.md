# System Patterns

## Core architectural pattern

Single-threaded event loop with mpv callback pushing events into SDL's queue.
All rendering happens on the main thread; mpv decoding happens on mpv's internal threads.

```
main thread                mpv internal threads
───────────────            ────────────────────
SDL_WaitEventTimeout()  ←── SDL_PushEvent()  ←── wakeup_callback()
↓ wakeup_event
needs_render = true
↓
mpv_render_context_render()   (renders decoded frame to FBO)
SDL_GL_SwapWindow()
```

## RAII resource management

All pointer resources use a uniform release helper:

```cpp
template<typename T, typename Deleter>
static void release(T*& ptr, Deleter del) {
    if (ptr) { del(ptr); ptr = nullptr; }
}
```

Usage: `release(mpv_gl, mpv_render_context_free)`.
Null-checks before release, nulls after — safe to call multiple times.

## Cleanup ordering invariant

The pixel buffer for the QR overlay is owned by `scaled_qr` (SDL_Surface).
mpv holds a raw pointer to this buffer via `overlay-add`.

**Rule**: always issue `overlay-remove` before calling `SDL_FreeSurface(scaled_qr)`.
This applies both in `update_qr_overlay()` (resize path) and in `cleanup()` (shutdown path).

Violating this rule causes mpv to read freed memory during a render call.

## Lazy resize pattern

`update_qr_overlay(w, h)` skips work if `w == last_w && h == last_h`.
`last_w` and `last_h` are updated **only after a successful blit**, not before.
This ensures failed allocations retry on the next resize rather than being silently skipped.

## Dual content mode

`main.cpp` dispatches between two construction paths at startup.
Both paths produce the same `KioskPlayer` instance with the same `run()` interface.
Adding a third content source (e.g. network stream) requires only a new constructor
and a detection branch in `main`.

```
bundle.bin exists? → KioskPlayer(BundleReader&)
                  → KioskPlayer(std::vector<std::string>&)
```

## Fatal error strategy

All unrecoverable errors call `die(const char*)` which prints to stderr and calls `exit(1)`.
No exceptions propagate out of any constructor. Resources allocated before the failure point
are leaked intentionally — `exit()` is imminent anyway and the OS reclaims them.

## Constants discipline

All magic values live in `src/config.h` as `inline constexpr`.
No numeric or string literals in `.cpp` files except file-local protocol constants
(`QR_OVERLAY_ID`, `QR_PIXEL_FMT` in `kiosk_player.cpp`).

## Header conventions

- `#pragma once` everywhere
- Constants in headers: `inline constexpr` (C++17 ODR-safe)
- No definitions in `.h` files except header-only modules (`video_scanner.h`, `utils.h`)
- Forward declarations used to minimise header coupling (`class BundleReader` in `kiosk_player.h`)

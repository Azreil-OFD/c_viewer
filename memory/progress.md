# Progress

## Done

### Core player
- [x] Fullscreen SDL2 window with OpenGL ES 2.0 context
- [x] mpv integration: hardware decode, playlist, looping
- [x] QR overlay via `mpv overlay-add` (lazy resize, pixel buffer lifetime correct)
- [x] Event loop: vsync-locked render, Q/Escape exit
- [x] Clean shutdown with correct resource release order

### Code quality
- [x] Decomposed from single `main.cpp` into `src/` modules
- [x] All magic values → `src/config.h` constants
- [x] RAII `release<T>()` helper
- [x] No memory leaks (verified by code audit)
- [x] Error paths in `init_mpv()` cleaned up (handles freed before `die()`)
- [x] All return values checked: `SDL_GL_MakeCurrent`, `SDL_BlitScaled`, `SDL_RegisterEvents`

### Bundle format (CVBF)
- [x] Binary format spec (`docs/bundle-format.md`)
- [x] `src/bundle.h` — packed structs, static_assert sizes
- [x] `src/bundle_reader.h/.cpp` — mmap reader, mpv stream protocol (`cvbin://`)
- [x] `KioskPlayer` updated with `BundleReader` constructor
- [x] `main.cpp` auto-detects `bundle.bin`, falls back to `media/`
- [x] Build verified clean with all new files

### Documentation
- [x] `docs/architecture.md` — file structure, init/cleanup order, platform constraints
- [x] `docs/bundle-format.md` — binary spec, Python packer example
- [x] `docs/qr-overlay.md` — overlay mechanism, resize handling, buffer ownership
- [x] `docs/mpv-integration.md` — API layers, wakeup, stream protocol, options
- [x] `docs/transcode.md` — ffmpeg workflow, format requirements
- [x] `docs/deployment.md` — RPi setup, systemd service, troubleshooting
- [x] `AGENTS.md` — AI agent guidance
- [x] `memory/` bank — project brief, context, patterns, tech, active state

### Video transcoding
- [x] `transcode.sh` — smart re-encode with skip-if-already-compatible logic
- [x] Produces H.264 Main profile, ≤720p, ≤30fps, AAC, MP4

## Not started / out of scope

- [ ] Bundle packer backend (user building separately)
- [ ] `CLAUDE.md` update to reflect current src/ structure
- [ ] OpenGL-based QR compositing (alternative to `overlay-add`)
- [ ] Bundle integrity check (e.g. CRC32 per entry)
- [ ] Bundle format v2 features (metadata, chapters, subtitles)
- [ ] Integration tests

## Build status

Builds cleanly on Arch Linux (x86_64, GCC) with `-Wall -Wextra`, zero warnings.
RPi cross-compile not tested but flags are correct (`-march=armv8-a+crc -mtune=cortex-a53`).

# Active Context

## Current state

The project is functionally complete and builds cleanly.
Both content modes (bundle and directory) are implemented and wired up.

## Recently completed work

1. **Decomposed `main.cpp`** into modular files under `src/`
2. **Refactored and cleaned** — named constants, RAII helpers, no magic values
3. **Fixed resource leaks and ordering bugs**:
   - use-after-free in `update_qr_overlay` (last_w/last_h updated too early)
   - freed pixel buffer before `mpv_render_context_free` in cleanup
   - mpv handle leak on `mpv_initialize` failure
   - `SDL_RegisterEvents` return value unchecked
4. **Implemented CVBF bundle format** — single `.bin` file for videos + QR
   - `src/bundle.h` — struct definitions with `#pragma pack` + `static_assert`
   - `src/bundle_reader.h/.cpp` — mmap-based reader, mpv stream protocol
   - `docs/bundle-format.md` — full spec + Python packer example
5. **Updated `KioskPlayer`** for dual content mode (file list or bundle)
6. **Updated `main.cpp`** — auto-detects `bundle.bin`, falls back to `media/`
7. **Documentation created**:
   - `docs/architecture.md` — updated with bundle, file structure, cleanup order
   - `docs/mpv-integration.md` — mpv API details, wakeup, stream protocol
   - `docs/transcode.md` — ffmpeg workflow, format requirements
   - `docs/deployment.md` — RPi OS setup, systemd service, troubleshooting
   - `AGENTS.md` — guidance for AI coding agents

## What's NOT done

- **No bundle packer in this repo** — the user is building a backend service for that.
  Python example is in `docs/bundle-format.md` for reference.
- **No tests** — the project has no test suite.
- **CLAUDE.md is outdated** — still describes the old single-file structure; hasn't been updated
  to reflect `src/` decomposition or bundle feature.
- `docs/architecture.md` was outdated (didn't mention bundle) — now fixed.

## Known limitations

- `hwdec=auto` may fall back to CPU decode if V4L2 M2M is unavailable. In that case
  set `hwdec` to `"v4l2m2m-copy"` explicitly in `init_mpv()`.
- No graceful handling of bundle file corruption beyond `die()` on parse errors.
- QR overlay uses `overlay-add` which is an internal mpv command — may break in future mpv versions.
  The stable alternative would be compositing the QR in OpenGL, but that requires a shader.

## Next logical steps (when work resumes)

1. Update `CLAUDE.md` to reflect current architecture
2. Backend packer service (separate repo, user's responsibility)
3. Optional: OpenGL-based QR compositing to eliminate `overlay-add` dependency

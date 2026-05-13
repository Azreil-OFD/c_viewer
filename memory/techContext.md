# Tech Context

## Language and standard

C++17. Required features used: `inline constexpr`, `std::filesystem`,
structured bindings, `std::string_view`, `if constexpr`.

## Dependencies

| Library | Version | Purpose |
|---|---|---|
| libmpv | system | Video decode + render API + stream protocol |
| SDL2 | 2.x | Window, OpenGL context, event loop, image loading surface |
| SDL2_image | 2.x | PNG/JPEG decode for QR image (`IMG_Load`, `IMG_Load_RW`) |
| CMake | ≥ 3.18 | Build system |
| pkg-config | any | Find library flags |

All dependencies are resolved via pkg-config (`sdl2`, `SDL2_image`, `mpv`).

## Build system

CMake with `find_package(PkgConfig)`. Sources:

```cmake
add_executable(c_viewer
    main.cpp
    src/bundle_reader.cpp
    src/kiosk_player.cpp
)
```

`-O2` is applied only for non-Debug builds via:
```cmake
$<$<NOT:$<CONFIG:Debug>>:-O2>
```
This avoids overriding CMake's `-O0 -g` in Debug mode.

## Platform matrix

| Platform | Arch | GL | HW decode | Display |
|---|---|---|---|---|
| Arch Linux x86_64 (dev) | x86_64 | Desktop GL / ES 2.0 | VAAPI / NVDEC / auto | Wayland (sway) or X11 |
| Raspberry Pi Zero 2 W (prod) | ARM64 | OpenGL ES 2.0 only | V4L2 M2M (VideoCore IV) | Wayland via Cage + KMS/DRM |

### RPi compile flags

```cmake
-DCMAKE_CXX_FLAGS="-march=armv8-a+crc -mtune=cortex-a53"
```

`+crc` enables the CRC32 instruction (present on Cortex-A53, used by some libs for checksums).

## OpenGL ES 2.0 constraint

SDL2 is configured to request ES 2.0:

```cpp
SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
```

On x86 this falls back to a compatibility context. On RPi this is the only supported profile.
mpv's `gpu-context=auto` detects the context type automatically.

## System calls used

| Call | Header | Purpose |
|---|---|---|
| `open` / `close` | `<fcntl.h>` | Open bundle file by fd |
| `fstat` | `<sys/stat.h>` | Get file size |
| `mmap` / `munmap` | `<sys/mman.h>` | Map bundle file into address space |

`MAP_PRIVATE | PROT_READ` — read-only, copy-on-write mapping.
Changes in the process do not write back to the file.

## Video format requirements

For hardware decode on VideoCore IV:
- Codec: **H.264** (not H.265, VP9, AV1)
- Profile: **Baseline or Main** (High profile may fall back to CPU)
- Level: ≤ 4.1 (up to 1080p@30fps)
- Resolution: ≤ **720p** recommended for Zero 2 W
- Frame rate: ≤ **30 fps**
- Audio: **AAC** or none (MP3/Opus requires software decode but is supported)
- Container: **MP4** (`.mp4`), or any container libmpv supports

`transcode.sh` produces files meeting all these requirements.

## Production display stack

```
Raspberry Pi OS Lite 64-bit (Bookworm)
└── systemd service (c_viewer.service)
    └── cage (Wayland kiosk compositor, uses KMS/DRM)
        └── c_viewer (SDL2/Wayland client)
            └── libmpv (video decode + GL render)
```

Key environment variables for the service:
- `XDG_RUNTIME_DIR=/run/user/1000`
- `WLR_BACKENDS=drm`
- `WLR_DRM_DEVICES=/dev/dri/card0`

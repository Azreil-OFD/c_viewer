# Product Context

## Problem being solved

Physical exhibition or retail displays need:
1. A video that loops continuously
2. A scannable QR code pointing to additional information
3. Zero manual operation after initial setup

Off-the-shelf players are either too heavy (full desktop), too limited (no overlay support),
or require proprietary infrastructure. `c_viewer` is a purpose-built minimal alternative.

## User roles

| Role | Interaction |
|---|---|
| **Viewer** | Walks past the display, watches video, scans QR — no software interaction |
| **Operator** | Sets up the RPi, updates content, monitors the service |
| **Developer** | Builds the binary, prepares video files, creates bundles |

## Content update workflow (operator perspective)

### Directory mode (simple)
```
Copy files to media/ → scp to RPi → systemctl restart c_viewer
```

### Bundle mode (production)
```
Backend assembles bundle.bin → copy bundle.bin to RPi → systemctl restart c_viewer
```

The user (owner of this repo) is building a backend service that will pack `bundle.bin` files.
The player is designed so the backend only needs to produce a single binary file.

## Key product decisions

**Why libmpv instead of GStreamer or FFmpeg directly?**
libmpv gives hardware-accelerated decoding, playlist support, and a clean render API
(mpv_render_context) in ~100 lines of integration code. GStreamer would need 5× more code
for the same feature set on RPi.

**Why SDL2 + OpenGL instead of a pure Wayland client?**
SDL2 handles Wayland/X11 portability transparently. The development machine is x86 Arch Linux;
using pure Wayland would break desktop testing.

**Why a custom binary bundle format?**
Simplifies deployment: one file replaces three (video1, video2, qr.png).
Also enables future features: checksums, versioning, metadata without filesystem conventions.

**Why mmap instead of read()?**
The RPi has ~500 MB RAM. Loading full video files into heap would exhaust memory.
mmap lets the kernel page in only what mpv needs as it streams.

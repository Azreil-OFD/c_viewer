# Project Brief

## What is c_viewer

A kiosk-mode video player for Raspberry Pi Zero 2 W.
Designed to run as the sole application on a headless display —
fullscreen looping video with a static QR code overlay.

## Purpose

Unattended digital signage or exhibition display:
- Loops one or more promotional/educational videos
- Shows a QR code (e.g. a URL or contact) in the top-right corner
- No UI, no input, no interaction expected from viewers
- Starts automatically on power-on, restarts on crash

## Scope constraints

- **Single binary**, no installer, no daemon manager config beyond a systemd service file
- Content delivery is a separate concern — the player just reads what's on disk (or in a bundle)
- No network connectivity, no dynamic content updates while running
- No audio-only or image-only modes; always video

## Success criteria

- Boots and starts playing within ~10 seconds of power-on
- Runs 24/7 without memory leaks or hangs
- Hardware-decoded video (no CPU decode) on RPi Zero 2 W
- QR overlay always visible, correctly positioned
- Survives HDMI hot-plug and display resolution changes gracefully

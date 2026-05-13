# Deployment — Raspberry Pi Zero 2 W

## Hardware

| Property | Value |
|---|---|
| Board | Raspberry Pi Zero 2 W |
| CPU | ARM Cortex-A53, quad-core 1 GHz (ARMv8-A) |
| RAM | 512 MB |
| GPU | VideoCore IV (OpenGL ES 2.0, H.264 HW decode) |
| Display | HDMI (micro) |
| OS | Raspberry Pi OS Lite 64-bit (Bookworm) |

## OS setup

**Use Raspberry Pi OS Lite (64-bit) — Bookworm.**

Flash with Raspberry Pi Imager. In the settings dialog before flashing:
- Set hostname, username/password (default: `pi`)
- Configure Wi-Fi SSID and password
- Enable SSH

### /boot/firmware/config.txt

Required entries:

```ini
# KMS/DRM driver — required for Wayland/Cage
dtoverlay=vc4-kms-v3d

# GPU memory allocation
gpu_mem=128

# Ensure HDMI is active even without monitor at boot
hdmi_force_hotplug=1
disable_overscan=1
hdmi_drive=2

# Optional: explicit resolution if monitor auto-detection fails
# hdmi_group=2
# hdmi_mode=82    # 1920x1080 @ 60Hz
# hdmi_mode=85    # 1280x720 @ 60Hz
```

Verify KMS is loaded after reboot:

```bash
ls /dev/dri/     # must show card0
lsmod | grep vc4
```

## Dependencies

```bash
sudo apt update && sudo apt full-upgrade -y
sudo apt install -y \
    git cmake build-essential pkg-config \
    libmpv-dev libsdl2-dev libsdl2-image-dev \
    libdrm-dev libegl1-mesa-dev libgles2-mesa-dev \
    cage

# verify mpv headers
pkg-config --modversion mpv
```

## Build on RPi

```bash
cd ~/c_viewer

cmake -B build \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_CXX_FLAGS="-march=armv8-a+crc -mtune=cortex-a53"

cmake --build build -j4

ls -lh build/c_viewer
```

## Content deployment

### Bundle mode (recommended for production)

Copy `bundle.bin` to the project root on RPi. The player auto-detects it.

```bash
# Build bundle on PC (see docs/bundle-format.md for packer)
python3 packer.py bundle.bin qr.png media/001_intro_rpi.mp4 media/002_main_rpi.mp4

# Copy to RPi
scp bundle.bin pi@<RPi-IP>:~/c_viewer/

# Restart player
ssh pi@<RPi-IP> "sudo systemctl restart c_viewer"
```

### Directory mode (development / fallback)

```bash
scp media/*_rpi.mp4 pi@<RPi-IP>:~/c_viewer/media/
scp qr.png          pi@<RPi-IP>:~/c_viewer/
```

## Manual test run

Must run from project root:

```bash
cd ~/c_viewer
cage -- ./build/c_viewer

# Over SSH (display must be active on the device)
export XDG_RUNTIME_DIR=/run/user/$(id -u)
cage -- ./build/c_viewer
```

## systemd autostart

### TTY autologin

```bash
sudo raspi-config
# 1 System Options → S5 Boot / Auto Login → B2 Console Autologin
```

Or manually:

```bash
sudo mkdir -p /etc/systemd/system/getty@tty1.service.d/
sudo tee /etc/systemd/system/getty@tty1.service.d/autologin.conf <<'EOF'
[Service]
ExecStart=
ExecStart=-/sbin/agetty --autologin pi --noclear %I $TERM
EOF
sudo systemctl daemon-reload
```

### Service file

```bash
sudo tee /etc/systemd/system/c_viewer.service <<'EOF'
[Unit]
Description=c_viewer Kiosk Player
After=systemd-user-sessions.service local-fs.target
Wants=local-fs.target

[Service]
Type=simple
User=pi
Group=pi
WorkingDirectory=/home/pi/c_viewer
ExecStartPre=/bin/sleep 2
ExecStart=/usr/bin/cage -- /home/pi/c_viewer/build/c_viewer
Restart=always
RestartSec=5
Environment=XDG_RUNTIME_DIR=/run/user/1000
Environment=WLR_BACKENDS=drm
Environment=WLR_DRM_DEVICES=/dev/dri/card0
StandardOutput=journal
StandardError=journal
SyslogIdentifier=c_viewer

[Install]
WantedBy=multi-user.target
EOF

sudo systemctl daemon-reload
sudo systemctl enable c_viewer
sudo systemctl start c_viewer
```

### Service management

```bash
sudo systemctl status c_viewer
journalctl -u c_viewer -f           # live logs
journalctl -u c_viewer -n 50        # last 50 lines
sudo systemctl restart c_viewer     # after content update
sudo systemctl stop c_viewer
```

## Troubleshooting

**`cage: no DRM device found`**
```bash
ls /dev/dri/
# If empty: dtoverlay=vc4-kms-v3d is missing from config.txt or vc4 module failed to load
dmesg | grep vc4
```

**Video stutters / CPU at 100%**
```bash
# Check HW decode is active
mpv --hwdec=auto --vo=gpu media/test.mp4
# Force V4L2 if auto fails: change hwdec to "v4l2m2m-copy" in init_mpv()

# Verify video is H.264 Main profile ≤ 720p
ffprobe -v error -select_streams v:0 \
    -show_entries stream=codec_name,profile,height \
    -of default=noprint_wrappers=1 media/video.mp4
```

**Black screen / wrong display output**
```bash
# List DRM devices
ls /dev/dri/
# Try card1 if card0 is wrong:
# Environment=WLR_DRM_DEVICES=/dev/dri/card1
```

**`pkg-config: mpv not found`**
```bash
sudo apt install libmpv-dev
pkg-config --libs mpv   # should return -lmpv
```

**QR overlay missing**
```bash
# Directory mode: qr.png must be in the project root
ls ~/c_viewer/qr.png

# Bundle mode: check that the bundle was packed with a QR entry
# (type=1 entry in the CVBF table)
```

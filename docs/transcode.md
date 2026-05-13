# Video transcoding

Transcoding must be done on a development PC (Arch Linux), not on the RPi Zero 2 W —
the Pi's CPU cannot encode H.264 in reasonable time.

## Why transcode

The VideoCore IV hardware decoder on RPi Zero 2 W supports:
- **Codec**: H.264 only (not H.265/HEVC, VP9, AV1)
- **Profile**: Baseline and Main (High profile at level > 4.1 falls back to CPU)
- **Resolution**: ≤ 720p for reliable hardware decode (1080p is technically possible but stresses the system)
- **Frame rate**: ≤ 30 fps

Source footage not meeting these constraints will decode in software, causing dropped frames and high CPU load.

## transcode.sh

```bash
./transcode.sh                  # process all files in media/
./transcode.sh --dry-run        # show ffmpeg commands without executing
./transcode.sh --res 720        # max height in pixels (default: 720)
./transcode.sh --crf 23         # quality: 18 (better) → 28 (smaller, worse)
./transcode.sh --preset fast    # libx264 preset: ultrafast / fast / medium / slow
./transcode.sh --dir ./media    # custom media directory
```

Output files receive the `_rpi` suffix: `video.mp4` → `video_rpi.mp4`.
If `video_rpi.mp4` already exists, the file is skipped.

## Skip condition

The script skips re-encoding if the source is already acceptable:
- codec is `h264`
- audio is `aac`, `pcm`, or absent
- height ≤ `MAX_RES`
- fps ≤ `MAX_FPS`
- H.264 profile is not High at level > 4.1

Skipped files are still copied into a new container with `-movflags +faststart`
(moves the moov atom to the beginning for fast seeking).

## ffmpeg parameters used

| Parameter | Value | Reason |
|---|---|---|
| `-c:v libx264` | — | Software H.264 encoder |
| `-profile:v main` | main | Supported by VideoCore IV HW decoder |
| `-level:v 4.1` | — | Supports up to 1080p@30fps |
| `-crf 23` | default | Constant Rate Factor; lower = better quality |
| `-preset fast` | default | Encoding speed vs compression tradeoff |
| `-vf scale=-2:min(ih,720),fps=fps=30` | — | Downscale keeping aspect ratio, cap FPS |
| `-c:a aac -b:a 128k -ac 2` | — | Stereo AAC audio |
| `-movflags +faststart` | — | moov atom at start of file |
| `-map 0:v:0 -map 0:a:0?` | — | Keep only first video and audio stream |

## Naming convention for playback order

mpv loads the playlist in the order files are provided. In **directory mode**, files are sorted
alphabetically by filesystem path. In **bundle mode**, they are sorted by the `name` field.

Use numeric prefixes to control order:

```
001_intro.mp4
002_product.mp4
003_outro.mp4
```

## Recommended workflow

```bash
# 1. Place source files in media/
cp /path/to/sources/*.mp4 media/

# 2. Transcode on PC (Arch)
./transcode.sh --res 720

# 3. Inspect transcoded files
find media/ -name "*_rpi.mp4" -exec ffprobe -v error \
    -show_entries stream=codec_name,profile,height,r_frame_rate \
    -of default=noprint_wrappers=1 {} \; -print

# 4. Either pack into bundle (recommended for production)
python3 tools/pack.py bundle.bin qr.png media/*_rpi.mp4

# 5. Or copy individually to RPi
scp media/*_rpi.mp4 pi@<RPi-IP>:~/c_viewer/media/
scp qr.png pi@<RPi-IP>:~/c_viewer/
```

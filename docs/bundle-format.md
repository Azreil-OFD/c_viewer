# Bundle format (CVBF)

Binary format for packaging video files and a QR image into a single deployable file.
All integers are **little-endian**.

## File layout

```
[Header   — 16 bytes  ]
[Entry[0] — 88 bytes  ]
[Entry[1] — 88 bytes  ]
...
[Entry[N-1]]
[--- data blobs, at offsets specified in entries ---]
```

## Header (16 bytes)

| Offset | Size | Type     | Field        | Value        |
|--------|------|----------|--------------|--------------|
| 0      | 4    | char[4]  | magic        | `"CVBF"`     |
| 4      | 4    | uint32   | version      | `1`          |
| 8      | 4    | uint32   | entry_count  | N            |
| 12     | 4    | uint32   | _reserved    | `0`          |

## Entry (88 bytes each)

| Offset | Size | Type     | Field      | Notes                              |
|--------|------|----------|------------|------------------------------------|
| 0      | 1    | uint8    | type       | `0` = video, `1` = QR image        |
| 1      | 7    | uint8[7] | _reserved  | write `0`                          |
| 8      | 8    | uint64   | offset     | byte offset from start of file     |
| 16     | 8    | uint64   | size       | data size in bytes                 |
| 24     | 64   | char[64] | name       | null-terminated filename           |

## Rules

- **Videos** are sorted alphabetically by `name` at load time; use names like
  `001_intro.mp4`, `002_main.mp4` to control playback order.
- **QR** — at most one entry with type `1`; PNG or JPEG, any size.
  The player scales it to 20% of screen height.
- **Data offsets** may be in any order but must not overlap.
- Recommended layout: place data immediately after the entry table,
  aligned to 4096 bytes for optimal `mmap` paging.

## Minimal Python packer example

```python
import struct, os, sys

MAGIC   = b'CVBF'
VERSION = 1
TYPE_VIDEO, TYPE_QR = 0, 1

def pack(output_path, video_paths, qr_path=None):
    entries = []
    if qr_path:
        entries.append((TYPE_QR,   os.path.basename(qr_path),   open(qr_path,  'rb').read()))
    for p in sorted(video_paths):
        entries.append((TYPE_VIDEO, os.path.basename(p), open(p, 'rb').read()))

    header_size = 16
    table_size  = 88 * len(entries)
    data_offset = header_size + table_size

    offsets = []
    cur = data_offset
    for _, _, data in entries:
        offsets.append(cur)
        cur += len(data)

    with open(output_path, 'wb') as f:
        f.write(struct.pack('<4sIII', MAGIC, VERSION, len(entries), 0))
        for i, (typ, name, data) in enumerate(entries):
            name_b = name.encode()[:63].ljust(64, b'\x00')
            f.write(struct.pack('<B7xQQ', typ, offsets[i], len(data)) + name_b)
        for _, _, data in entries:
            f.write(data)

if __name__ == '__main__':
    pack('bundle.bin', sys.argv[2:], qr_path=sys.argv[1])
    # usage: python packer.py qr.png video1.mp4 video2.mp4
```

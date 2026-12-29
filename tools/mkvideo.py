#!/usr/bin/env python3
"""Emit patched copies of the Multiboot2 kernel with different framebuffer
request tag resolution.  Index order must match boot_k/grub.cfg, mkvideo.py
and Settings app (WCTRES.CFG default index)."""
import os
import sys

src, outdir = sys.argv[1], sys.argv[2]
data = bytearray(open(src, "rb").read())
magic = bytes.fromhex("d65052e800000000")
pos = data.find(magic)
assert pos >= 0, "multiboot2 header not found"
tag = bytes.fromhex("0500000014000000")
assert data[pos + 16:pos + 24] == tag, "fb tag not found at %d: %s" % (pos, data[pos:pos + 40].hex())
os.makedirs(outdir, exist_ok=True)
MODES = [
    ("720", 1280, 720),    # index 0: default 720p
    ("768", 1366, 768),    # index 1
    ("900", 1600, 900),    # index 2
    ("1080", 1920, 1080),  # index 3
    ("1440", 2560, 1440),  # index 4
    ("1024", 1024, 768),   # index 5
]
for name, w, h in MODES:
    b = bytearray(data)
    b[pos + 24:pos + 32] = w.to_bytes(4, "little") + h.to_bytes(4, "little")
    open(os.path.join(outdir, "WCT-OS-kernel-%s.elf" % name), "wb").write(b)
print("video kernels emitted:", ", ".join("%s=%dx%d" % m for m in MODES))
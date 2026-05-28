#!/usr/bin/env python3
"""Render plasma output as a terminal-style PNG screenshot."""
import subprocess, os, re
from PIL import Image, ImageDraw, ImageFont

OUTFILE = "/home/igi/codex/c++/ascii_plasma/screenshot.png"

# Capture raw output with ANSI codes intact
os.chdir("/home/igi/codex/c++/ascii_plasma")
p = subprocess.run(["timeout", "2", "./build/plasma"], capture_output=True, timeout=5)
raw = (p.stdout or b"") + (p.stderr or b"")
raw = raw.decode("utf-8", errors="replace")

# Parse ANSI-colored output into line segments with colors
# We strip movement codes and just keep the content with SGR colors
lines_raw = raw.split("\n")

# Extract one full frame — skip early lines until we see a dense pattern
# then take ~45 lines
segments_per_line = []
for line in lines_raw:
    if not line.strip() or "\x1b7" in line or "\x1b8" in line:
        continue
    # Split into text + color segments
    parts = re.split(r"(\x1b\[[0-9;]*)m", line)
    segs = []
    fg = (180, 180, 180)
    for p in parts:
        if p.startswith("\x1b[") and p.endswith(""):
            code = p[2:]
            if not code or code == "0":
                fg = (180, 180, 180)
            elif code.startswith("38;2;"):
                try:
                    _, _, r, g, b = code.split(";")
                    fg = (int(r), int(g), int(b))
                except:
                    pass
        elif p:
            segs.append(("".join(c for c in p if ord(c) >= 32 or c in "\t"), fg))
    if segs:
        segments_per_line.append(segs)

# Take 45 lines from the middle (where logos appear)
if len(segments_per_line) > 60:
    start = (len(segments_per_line) - 45) // 2
    segments_per_line = segments_per_line[start:start+45]

print(f"Rendering {len(segments_per_line)} lines")

# Font setup
try:
    font = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf", 14)
except:
    try:
        font = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf", 14)
    except:
        font = ImageFont.load_default()

# Measure char width
sample = "MW"
bbox = font.getbbox(sample)
cw = (bbox[2] - bbox[0]) // 2
ch = bbox[3] - bbox[1] + 2
pad = 16

# Calculate image size
max_cols = max(sum(len(t) for t, _ in segs) for segs in segments_per_line)
img_w = max_cols * cw + pad * 2
img_h = len(segments_per_line) * ch + pad * 2 + 24  # +24 for title bar

img = Image.new("RGB", (img_w, img_h), (16, 16, 20))
draw = ImageDraw.Draw(img)

# Title bar
draw.rectangle([(0, 0), (img_w, 24)], fill=(40, 42, 48))
draw.text((8, 4), "  ascii-kicker-2026  —  plasma  —  terminal  —  GOOD NIGHT OWLS", fill=(160, 162, 170), font=font)
draw.line([(0, 24), (img_w, 24)], fill=(60, 62, 68))

# Render content
for y, segs in enumerate(segments_per_line):
    x = pad
    for text, color in segs:
        if not text:
            continue
        draw.text((x, pad + 24 + y * ch), text, fill=color, font=font)
        x += len(text) * cw

img.save(OUTFILE)
print(f"Saved: {OUTFILE} ({img_w}x{img_h})")

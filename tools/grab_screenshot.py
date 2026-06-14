#!/usr/bin/env python3
"""Capture a frame from the plasma demo and render as terminal PNG screenshot."""

import re
import subprocess
import sys
from PIL import Image, ImageDraw, ImageFont

WIDTH, HEIGHT = 160, 80
CELL_W, CELL_H = 10, 20  # terminal cell size
FONT_SIZE = 16
PAD = 20

def capture_frame():
    """Run plasma briefly and capture one clean frame."""
    import os
    os.chdir(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    result = subprocess.run(
        ["timeout", "2", "./build/plasma"],
        capture_output=True, text=True, timeout=5
    )
    raw = result.stdout + result.stderr
    return raw

def strip_ansi(text):
    """Remove ANSI escape sequences, keep text."""
    return re.sub(r'\x1b\[[0-9;]*[a-zA-Z]', '', text)

def parse_ansi_frames(text):
    """Parse ANSI-colored output into a list of (text, color) segments per line."""
    lines = text.split('\n')
    frames = []
    for line in lines:
        if not line.strip():
            continue
        # Split by ANSI codes
        parts = re.split(r'(\x1b\[[0-9;]*m)', line)
        segments = []
        current_fg = (200, 200, 200)  # default gray
        for p in parts:
            if p.startswith('\x1b['):
                code = p[2:-1]
                if code == '0' or code == '':
                    current_fg = (200, 200, 200)
                elif code.startswith('38;2;'):
                    try:
                        _, _, r, g, b = code.split(';')
                        current_fg = (int(r), int(g), int(b))
                    except:
                        pass
            elif p.strip():
                segments.append((p, current_fg))
        if segments:
            frames.append(segments)
            if len(frames) >= 20:
                break
    return frames

def render_terminal_screenshot(frames, output_path):
    """Render parsed frames as a terminal-style PNG."""
    cols = WIDTH
    rows = min(len(frames), HEIGHT)
    img_w = cols * CELL_W + PAD * 2
    img_h = rows * CELL_H + PAD * 2

    img = Image.new('RGB', (img_w, img_h), (20, 20, 20))
    draw = ImageDraw.Draw(img)

    try:
        font = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf", FONT_SIZE)
    except:
        try:
            font = ImageFont.truetype("/usr/share/fonts/truetype/freefont/FreeMono.ttf", FONT_SIZE)
        except:
            font = ImageFont.load_default()

    for y, segments in enumerate(frames):
        x = PAD
        for text, color in segments:
            draw.text((x, PAD + y * CELL_H), text, fill=color, font=font)
            # Rough width estimate
            x += len(text) * CELL_W

    # Draw terminal border / title bar
    draw.rectangle([0, 0, img_w - 1, 22], fill=(50, 50, 55))
    draw.text((8, 2), "plasma — ascii-kicker-2026", fill=(180, 180, 180), font=font)
    draw.rectangle([0, 22, img_w - 1, 22], fill=(80, 80, 85))

    img.save(output_path)
    print(f"Screenshot saved: {output_path}")

if __name__ == "__main__":
    raw = capture_frame()
    clean = strip_ansi(raw)
    # Find the most visually dense section (middle of output has the actual frame)
    lines = clean.split('\n')
    print(f"Captured {len(lines)} lines of output")
    # Save the text version too
    import os
    tmp_path = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "plasma_clean.txt")
    with open(tmp_path, "w") as f:
        f.write('\n'.join(lines[:160]))
    render_terminal_screenshot(parse_ansi_frames(raw), sys.argv[1] if len(sys.argv) > 1 else "screenshot.png")

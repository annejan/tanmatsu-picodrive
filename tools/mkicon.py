#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
#
# Draws the app's icons: a black game pad with a round direction disc on the
# left and three buttons in a rising row on the right.
# Run from the repository root: tools/mkicon.py
from PIL import Image, ImageDraw


def icon(size, scale=8):
    n = size * scale
    img = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    body = (0x18, 0x18, 0x20, 255)
    edge = (0x58, 0x58, 0x68, 255)
    w = max(1, n // 40)
    # the pad: two round grips and a bar between them
    d.ellipse([n * 0.02, n * 0.22, n * 0.52, n * 0.78], fill=body, outline=edge, width=w)
    d.ellipse([n * 0.48, n * 0.22, n * 0.98, n * 0.78], fill=body, outline=edge, width=w)
    d.rectangle([n * 0.27, n * 0.24, n * 0.73, n * 0.70], fill=body)
    d.line([n * 0.27, n * 0.24, n * 0.73, n * 0.24], fill=edge, width=w)
    d.line([n * 0.30, n * 0.70, n * 0.70, n * 0.70], fill=edge, width=w)
    # the direction disc with its cross
    cx, cy, r = n * 0.27, n * 0.50, n * 0.15
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=(0x48, 0x48, 0x54, 255))
    a, b = n * 0.11, n * 0.035
    d.rectangle([cx - a, cy - b, cx + a, cy + b], fill=(0xB0, 0xB0, 0xBC, 255))
    d.rectangle([cx - b, cy - a, cx + b, cy + a], fill=(0xB0, 0xB0, 0xBC, 255))
    # three buttons, each a little higher than the one before
    for i in range(3):
        x, y, r = n * (0.58 + 0.125 * i), n * (0.58 - 0.07 * i), n * 0.055
        d.ellipse([x - r, y - r, x + r, y + r], fill=(0xE8, 0x40, 0x30, 255))
    # the start button
    d.rounded_rectangle([n * 0.44, n * 0.36, n * 0.56, n * 0.41], radius=n * 0.02, fill=(0x30, 0x80, 0xE0, 255))
    return img.resize((size, size), Image.LANCZOS)


for s in (16, 32, 64):
    icon(s).save(f"metadata/icon{s}.png")

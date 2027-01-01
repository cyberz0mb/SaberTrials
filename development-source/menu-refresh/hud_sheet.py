"""Draws the one sheet the chat box and the vote pop-up use.

usage: hud_sheet.py MENU_ART_DIR AUREBESH.png OUT.png

The client keeps its built-in pictures in numbered slots and only one was
left, so the lettering, the Aurebesh letters and the panel light share it.
All of it is white with the shape in alpha; the game tints it.
"""
import sys
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw

menu, aurebesh, out = Path(sys.argv[1]), Path(sys.argv[2]), Path(sys.argv[3])
alpha = np.zeros((1024, 1024), float)


def put(x, y, a):
    alpha[y:y + a.shape[0], x:x + a.shape[1]] = a


def menu_art(name):
    return np.asarray(Image.open(menu / f"{name}.png").convert("RGBA"), float)[..., 3] / 255


def drawn(size, paint):
    scale = 8
    image = Image.new("L", (size * scale, size * scale))
    paint(ImageDraw.Draw(image), size * scale)
    return np.asarray(image.resize((size, size), Image.LANCZOS), float) / 255


put(0, 0, menu_art("type")[:496])                        # 16 x 6 letters, 64 x 80 each
glyphs = np.asarray(Image.open(aurebesh).convert("RGBA"), float)
put(0, 512, glyphs[..., 3] / 255)                        # A to Z, 8 to a row, 64 x 64 each
put(512, 512, menu_art("blade_glow"))                    # 512 x 64
put(512, 592, menu_art("blade_core"))                    # 512 x 64
put(512, 672, menu_art("button_fill"))                   # 256 x 128
put(768, 672, menu_art("button_edge"))                   # 256 x 128
t = (np.arange(256) + .5) / 256
put(0, 784, np.tile(1 - t * t * (3 - 2 * t), (16, 1)))   # light that fades to the right
plane = lambda d, s: (d.polygon([(.08 * s, .46 * s), (.94 * s, .08 * s), (.42 * s, .62 * s)], fill=255),
                      d.polygon([(.94 * s, .08 * s), (.68 * s, .92 * s), (.47 * s, .67 * s)], fill=170),
                      d.polygon([(.42 * s, .62 * s), (.60 * s, .46 * s), (.47 * s, .67 * s), (.40 * s, .88 * s)], fill=120))
put(272, 784, drawn(64, plane))
chevron = lambda d, s: d.line([(.62 * s, .2 * s), (.34 * s, .5 * s), (.62 * s, .8 * s)], fill=255, width=int(.11 * s), joint="curve")
put(344, 784, drawn(64, chevron))                        # points left; drawn mirrored for right
y, x = np.mgrid[0:64, 0:64] + .5
r = np.hypot(x - 32, y - 32) / 32
put(416, 784, np.clip(1 - r, 0, 1) ** 2.2)               # soft light
image = np.zeros((1024, 1024, 4), np.uint8)
image[..., :3] = 255
image[..., 3] = np.round(np.clip(alpha, 0, 1) * 255)
Image.fromarray(image, "RGBA").save(out, optimize=True)

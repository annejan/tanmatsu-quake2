# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: CC0-1.0
#
# Usage: python3 tools/mkicon.py metadata
# Draws the app icon: a riveted steel tile with a glowing green numeral II.
# Original art: not id Software's Quake II logo.
import math, sys
from PIL import Image, ImageDraw, ImageFilter

S = 512
out = sys.argv[1]

img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
d = ImageDraw.Draw(img)
# tile: dark rusted metal, a lighter plate inside
d.rounded_rectangle((8, 8, S - 8, S - 8), radius=72, fill=(34, 40, 46, 255))
d.rounded_rectangle((44, 44, S - 44, S - 44), radius=40, fill=(62, 72, 80, 255))
d.rounded_rectangle((8, 8, S - 8, S - 8), radius=72, outline=(14, 18, 22, 255), width=14)
# rivets in the corners and the middle of each side
for x, y in [(80, 80), (S - 80, 80), (80, S - 80), (S - 80, S - 80), (S // 2, 26 + 0), (S // 2, S - 26)]:
    if y in (26, S - 26):
        continue
    d.ellipse((x - 16, y - 16, x + 16, y + 16), fill=(24, 28, 32, 255))
    d.ellipse((x - 11, y - 13, x + 9, y + 7), fill=(130, 142, 150, 255))

# the numeral II: two upright strokes between two bars, in green
c = S / 2
def rune(draw, colour, w):
    for dx in (-60, 60):
        draw.line([(c + dx, c - 130), (c + dx, c + 130)], fill=colour, width=w)
    for dy in (-140, 140):
        draw.line([(c - 120, c + dy), (c + 120, c + dy)], fill=colour, width=w)

glow = Image.new("RGBA", (S, S), (0, 0, 0, 0))
rune(ImageDraw.Draw(glow), (60, 220, 60, 200), 54)
glow = glow.filter(ImageFilter.GaussianBlur(18))
img.alpha_composite(glow)
rune(d, (110, 240, 90, 255), 26)
rune(d, (220, 255, 200, 255), 8)

for size in (16, 32, 64):
    img.resize((size, size), Image.LANCZOS).save(f"{out}/icon{size}.png")

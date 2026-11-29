#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""
Draws the artwork: the icon (sce_sys/icon0.png, 512x512), the home screen background
(assets/brand/pic1_base.png, 1920x1080) and the banner on the front page (docs/banner.png).
Run with a Python that has Pillow, after make_covers.py.
"""
import os

from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FONT = os.path.join(ROOT, "assets", "fonts", "DMSans-Bold.ttf")


STRIPES = [(214, 40, 48), (250, 205, 40), (40, 180, 80), (30, 160, 220)]
WHITE = (238, 240, 246)
YELLOW = (250, 205, 40)


def scene(w, h):
    """A dark room with a soft light behind where the tapes stand, and the four stripes."""
    im = Image.new("RGB", (w, h), (9, 10, 17))
    light = Image.new("L", (w // 8, h // 8), 0)
    d = ImageDraw.Draw(light)
    d.ellipse([w * 0.50 / 8, h * 0.02 / 8, w * 1.02 / 8, h * 0.92 / 8], fill=120)
    light = light.filter(ImageFilter.GaussianBlur(h / 90)).resize((w, h), Image.BICUBIC)
    im.paste(Image.new("RGB", (w, h), (54, 62, 128)), (0, 0), light)
    return im


def stripes(im, x, width, top, lean):
    s = 3
    layer = Image.new("RGBA", (im.width * s, im.height * s), (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    for i, c in enumerate(STRIPES):
        x0 = x + i * width
        d.polygon([(x0 * s, im.height * s), ((x0 + width) * s, im.height * s), ((x0 + width + lean) * s, top * s),
                   ((x0 + lean) * s, top * s)], fill=c + (255,))
    layer = layer.resize(im.size, Image.LANCZOS)
    im.paste(layer, (0, 0), layer)


def tape(im, name, cx, cy, height, angle, dim):
    """One cassette box from assets/covers, turned a little, with a shadow."""
    cover = Image.open(os.path.join(ROOT, "assets", "covers", name + ".png")).convert("RGB")
    width = int(height * cover.width / cover.height)
    cover = cover.resize((width, height), Image.LANCZOS)
    if dim < 1:
        cover = Image.blend(Image.new("RGB", cover.size, (9, 10, 17)), cover, dim)
    box = Image.new("RGBA", (width + 12, height + 12), (200, 206, 224, 255))
    box.paste(cover, (6, 6))
    box = box.rotate(angle, Image.BICUBIC, expand=True)
    x, y = cx - box.width // 2, cy - box.height // 2
    shadow = Image.new("L", im.size, 0)
    shadow.paste(box.getchannel("A").point(lambda a: a * 170 // 255), (x + 18, y + 26))
    im.paste(Image.new("RGB", im.size, (0, 0, 0)), (0, 0), shadow.filter(ImageFilter.GaussianBlur(20)))
    im.paste(box, (x, y), box)


def words(im, x, y, size, lines):
    d = ImageDraw.Draw(im)
    title = ImageFont.truetype(FONT, size)
    d.text((x, y), "Furry", font=title, fill=WHITE)
    d.text((x + d.textlength("Furry", font=title), y), "5ZX", font=title, fill=YELLOW)
    y += int(size * 1.35)
    for text, px, colour in lines:
        d.text((x + 6, y), text, font=ImageFont.truetype(FONT, px), fill=colour)
        y += int(px * 1.5)


def shelf(im, cx, cy, height):
    step = int(height * 0.43)
    tape(im, "tape2", cx - step * 2, cy + height // 14, int(height * 0.74), 9, 0.55)
    tape(im, "tape3", cx + step * 2, cy + height // 14, int(height * 0.74), -9, 0.55)
    tape(im, "tape1", cx - step, cy + height // 40, int(height * 0.87), 5, 0.8)
    tape(im, "basic", cx + step, cy + height // 40, int(height * 0.87), -5, 0.8)
    tape(im, "welcome", cx, cy, height, 0, 1)


def home():
    im = scene(1920, 1080)
    stripes(im, 1500, 70, 640, 260)
    shelf(im, 1390, 440, 500)
    # the console writes its own title and buttons over the lower left
    words(im, 110, 190, 150, [("The Speccy is back, on PS5", 50, WHITE), ("Plug in a USB keyboard and type", 36, (160, 170, 205))])
    out = os.path.join(ROOT, "assets", "brand", "pic1_base.png")
    os.makedirs(os.path.dirname(out), exist_ok=True)
    im.save(out, optimize=True)
    print(out)


def banner():
    im = scene(1600, 560)
    stripes(im, 1330, 52, 200, 180)
    shelf(im, 1180, 285, 400)
    words(im, 80, 130, 130, [("The Speccy is back, on PS5", 42, WHITE), ("A ZX Spectrum for jailbroken consoles", 30, (160, 170, 205))])
    out = os.path.join(ROOT, "docs", "banner.png")
    im.save(out, optimize=True)
    print(out)


def main():
    home()
    banner()
    icon()


def icon():
    """The miner's cassette, square: the name above, him standing on the cavern floor."""
    s = 3  # draw large, then shrink for smooth edges
    n = 512 * s
    im = Image.new("RGB", (n, n))
    d = ImageDraw.Draw(im)
    for y in range(n):
        t = y / n
        d.line([(0, y), (n, y)], fill=tuple(int(a + (b - a) * t) for a, b in zip((22, 27, 70), (6, 6, 18))))
    for i, col in enumerate(STRIPES):
        x = (292 + i * 52) * s
        d.polygon([(x, n), (x + 52 * s, n), (x + 202 * s, 196 * s), (x + 150 * s, 196 * s)], fill=col)
    # a lamp's pool of light behind him
    glow = Image.new("L", (512, 512), 0)
    g = ImageDraw.Draw(glow)
    for r in range(190, 0, -5):
        g.ellipse([170 - r, 320 - r, 170 + r, 320 + r], fill=int(105 * (1 - r / 190)))
    im.paste(Image.new("RGB", im.size, (255, 214, 130)), (0, 0), glow.resize(im.size, Image.BICUBIC))
    d = ImageDraw.Draw(im)
    for x in range(0, 540, 48):
        d.rectangle([x * s, 440 * s, (x + 44) * s, 470 * s], fill=(120, 92, 66))
        d.rectangle([(x - 24) * s, 474 * s, (x + 20) * s, 504 * s], fill=(90, 69, 49))
    miner = Image.open(os.path.join(ROOT, "assets", "art", "miner.png")).convert("RGBA")
    miner = miner.crop(miner.getchannel("A").getbbox())
    height = 270
    width = int(height * miner.width / miner.height)
    big = miner.resize((width * s, height * s), Image.NEAREST)
    im.paste(big, (52 * s, (444 - height) * s), big)
    title = ImageFont.truetype(FONT, 108 * s)
    left = (n - d.textlength("Furry5ZX", font=title)) / 2
    d.text((left, 30 * s), "Furry", font=title, fill=WHITE)
    d.text((left + d.textlength("Furry", font=title), 30 * s), "5ZX", font=title, fill=YELLOW)
    out = os.path.join(ROOT, "sce_sys", "icon0.png")
    im.resize((512, 512), Image.LANCZOS).save(out)
    print(out)


if __name__ == "__main__":
    main()

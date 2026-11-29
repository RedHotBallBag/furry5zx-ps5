#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""
Draws the cassette covers used when a game has none of its own (assets/covers/*.png, 640 x 450):
four "tape" covers starring the miner from Lantern Miner, one for BASIC and one for the welcome
program. The miner artwork is Copyright (C) RedHotBallBag and is not covered by the GPL.

    python tools/make_covers.py <player_miner.png>     (keeps the copy in assets/art/ after that)
"""
import os
import shutil
import sys

from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BOLD = os.path.join(ROOT, "assets", "fonts", "DMSans-Bold.ttf")
MONO = os.path.join(ROOT, "assets", "fonts", "JetBrainsMono-Bold.ttf")
MINER = os.path.join(ROOT, "assets", "art", "miner.png")
OUT = os.path.join(ROOT, "assets", "covers")
W, H, S = 640, 450, 3
STRIPES = [(214, 40, 48), (250, 205, 40), (40, 180, 80), (30, 160, 220)]
WHITE = (240, 242, 248)


def canvas(top, bottom):
    im = Image.new("RGB", (W * S, H * S))
    d = ImageDraw.Draw(im)
    for y in range(H * S):
        t = y / (H * S)
        d.line([(0, y), (W * S, y)], fill=tuple(int(a + (b - a) * t) for a, b in zip(top, bottom)))
    return im, d


def text(d, x, y, s, size, colour, font=BOLD, centre=False):
    f = ImageFont.truetype(font, size * S)
    if centre:
        x -= d.textlength(s, font=f) / S / 2
    d.text((x * S, y * S), s, font=f, fill=colour)


def stripes(d, x, bottom, width, height, lean):
    for i, c in enumerate(STRIPES):
        x0 = x + i * width
        d.polygon([(x0 * S, bottom * S), ((x0 + width) * S, bottom * S), ((x0 + width + lean) * S, (bottom - height) * S),
                   ((x0 + lean) * S, (bottom - height) * S)], fill=c)


def header(d):
    d.rectangle([0, 0, W * S, 46 * S], fill=(8, 8, 10))
    text(d, 18, 12, "ZX SPECTRUM", 19, WHITE)
    for i, c in enumerate(STRIPES):
        d.rectangle([(W - 88 + i * 18) * S, 14 * S, (W - 74 + i * 18) * S, 32 * S], fill=c)


def finish(im, name):
    im.resize((W, H), Image.LANCZOS).save(os.path.join(OUT, name + ".png"))


def tape(index, top, bottom, ground, miner):
    im, d = canvas(top, bottom)
    header(d)
    stripes(d, 392, H, 40, 190, 90)
    # a cavern floor, a lamp's pool of light, and the miner standing in it
    glow = Image.new("L", im.size, 0)
    g = ImageDraw.Draw(glow)
    for r in range(170, 0, -6):
        g.ellipse([(140 - r) * S, (270 - r) * S, (140 + r) * S, (270 + r) * S], fill=int(100 * (1 - r / 170)))
    im.paste(Image.new("RGB", im.size, (255, 214, 130)), (0, 0), glow)
    d = ImageDraw.Draw(im)
    for x in range(0, W, 36):
        d.rectangle([x * S, 368 * S, (x + 33) * S, 390 * S], fill=ground)
        d.rectangle([(x - 18) * S, 393 * S, (x + 15) * S, 415 * S], fill=tuple(v * 3 // 4 for v in ground))
    mw = 190
    mh = int(mw * miner.height / miner.width)
    big = miner.resize((mw * S, mh * S), Image.NEAREST)
    im.paste(big, (42 * S, (372 - mh) * S), big)
    text(d, 18, 423, "FURRY5ZX TAPE", 14, WHITE, MONO)
    finish(im, f"tape{index}")


def basic():
    im, d = canvas((206, 206, 206), (170, 170, 170))
    header(d)
    for i, line in enumerate(["10 PRINT \"PS5\"", "20 GO TO 10", "RUN", "PS5", "PS5", "PS5", "PS5"]):
        text(d, 36, 80 + i * 36, line, 26, (10, 10, 10), MONO)
    d.rectangle([36 * S, 340 * S, 58 * S, 370 * S], fill=(10, 10, 10))
    text(d, 39, 340, "K", 24, (230, 230, 230), MONO)
    stripes(d, 440, H, 34, 160, 80)
    text(d, 34, 384, "BASIC", 46, (10, 10, 10))
    finish(im, "basic")


def welcome():
    im, d = canvas((12, 13, 20), (4, 4, 10))
    header(d)
    stripes(d, 330, H, 52, 330, 180)
    d = ImageDraw.Draw(im)
    text(d, 34, 80, "Furry", 96, WHITE)
    text(d, 34, 186, "5ZX", 96, (250, 205, 40))
    text(d, 38, 320, "Keyboard check", 28, WHITE)
    text(d, 38, 396, "by Superfurry", 28, WHITE)
    finish(im, "welcome")


def main():
    if len(sys.argv) > 1:
        os.makedirs(os.path.dirname(MINER), exist_ok=True)
        shutil.copyfile(sys.argv[1], MINER)
    miner = Image.open(MINER).convert("RGBA")
    miner = miner.crop(miner.getchannel("A").getbbox())
    os.makedirs(OUT, exist_ok=True)
    tape(1, (20, 24, 64), (6, 6, 18), (120, 92, 66), miner)
    tape(2, (66, 16, 40), (16, 4, 12), (110, 110, 128), miner)
    tape(3, (8, 52, 52), (2, 14, 16), (150, 104, 48), miner)
    tape(4, (44, 30, 10), (10, 6, 2), (96, 120, 80), miner)
    basic()
    welcome()
    print("covers in", OUT)


if __name__ == "__main__":
    main()

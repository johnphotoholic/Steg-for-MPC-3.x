#!/usr/bin/env python3
"""Draws Steg's pictures for the MPC's own pages: its tile among the instruments, and the icon on the TRACK EDIT key.
   python3 plugins/Steg/make_tile_art.py        (in the folder of the SDK, before tools/build.py)"""
import os
import sys
from PIL import Image, ImageChops, ImageDraw, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tools"))
import skin_art  # noqa: E402

K = 6
BEAT = ((-1, 0), (.0, 0), (.08, .14), (.16, 0), (.24, 0), (.29, -.16), (.40, 1), (.52, -.48), (.59, 0), (.72, 0), (.82, .26), (.92, 0), (2, 0))   # P, QRS and T


def screen(w, h, glow, low=(3, 48, 34), high=(24, 150, 102)):
    """The heart monitor's glass in a strong green, brightest at `glow`, with its grid."""
    W, H = w * K, h * K
    light = Image.radial_gradient("L").resize((int(W * 1.5), int(H * 2.4)), Image.LANCZOS).point(lambda v: 255 - v)
    mask = Image.new("L", (W, H), 0)
    mask.paste(light, (int(W * glow[0] - light.width / 2), int(H * glow[1] - light.height / 2)))
    im = Image.composite(Image.new("RGB", (W, H), high), Image.new("RGB", (W, H), low), mask)
    grid = Image.new("L", (W, H), 0)
    d = ImageDraw.Draw(grid)
    for x in range(-2 * K, W, 14 * K):
        d.line((x, 0, x, H), fill=34, width=K)
    for y in range(-1 * K, H, 14 * K):
        d.line((0, y, W, y), fill=34, width=K)
    im.paste((190, 255, 225), (0, 0), grid)
    return im


def beat(im, x0, x1, base, tall, thick):
    """One heartbeat between x0 and x1, on a line across the whole picture."""
    W, H = im.size
    line = Image.new("L", (W, H), 0)
    pts = [((x0 + (x1 - x0) * q) * K, (base - v * tall) * K) for q, v in BEAT]
    d = ImageDraw.Draw(line)
    d.line(pts, fill=255, width=int(thick * K), joint="curve")
    for x, y in pts:
        r = thick * K / 2
        d.ellipse((x - r, y - r, x + r, y + r), fill=255)
    for radius, much in ((7, 1.5), (2.5, 1.2)):
        im.paste((120, 255, 200), (0, 0), line.filter(ImageFilter.GaussianBlur(radius * K)).point(lambda v: min(255, int(v * much))))
    im.paste((236, 255, 247), (0, 0), line)


def wordmark(width):
    """The logo without the small line under it, which nobody could read at this size."""
    logo = Image.open(os.path.join(HERE, "logo", "steg-logo.png")).convert("RGBA")
    logo = logo.crop(logo.getbbox())
    w, h = logo.size
    logo.paste((0, 0, 0, 0), (int(w * .29), int(h * .70), w, h))
    return logo.resize((width * K, round(width * K * h / w)), Image.LANCZOS)


def tile():
    w, h = 270, 110
    im = screen(w, h, (.62, .5))
    beat(im, 112, 226, 86, 18, 3.2)
    logo = wordmark(226)
    at = ((w * K - logo.width) // 2, 20 * K)
    im = im.convert("RGBA")
    dark = Image.new("L", im.size, 0)
    dark.paste(logo.getchannel("A"), at)
    im.paste((0, 22, 15, 255), (0, 0), dark.filter(ImageFilter.GaussianBlur(4 * K)).point(lambda v: min(200, v * 11 // 10)))
    im.alpha_composite(logo, at)
    corners = Image.new("L", im.size, 0)
    ImageDraw.Draw(corners).rounded_rectangle((0, 0, im.width - 1, im.height - 1), 4 * K, fill=255)
    im.putalpha(corners)
    return im.resize((w, h), Image.LANCZOS)


def icon_picture():
    im = screen(64, 64, (.5, .5), (14, 128, 88), (54, 208, 148))
    lit = im.copy()
    beat(lit, 2, 62, 40, 30, 2.4)
    return Image.blend(im, lit, .5)   # half as bright, so that the arrow stays in front


if __name__ == "__main__":
    out = os.path.join(HERE, "browser_images")
    os.makedirs(out, exist_ok=True)
    tile().save(os.path.join(out, "soundsmode.png"), optimize=True)
    print(skin_art.track_edit_icon(icon_picture(), os.path.join(out, "trackedit.png"))[1])

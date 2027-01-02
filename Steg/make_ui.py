"""Draws the pictures in assets/ and writes ui.json for the pages of Steg. Needs Pillow.

Usage, from anywhere: python3 make_ui.py <SDK folder>/tools/fonts
Then: delete skins/, run the SDK's build.py, run make_skin.py, run build.py again.
"""
import json, os, subprocess, sys, tempfile
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ASSETS = os.environ.get("STEG_ASSETS") or os.path.join(HERE, "assets")
FONT = os.path.join(sys.argv[1], "TitilliumWeb-SemiBold.ttf")
CLEAR = (0, 0, 0, 0)
os.makedirs(ASSETS, exist_ok=True)


K4 = 4   # everything is drawn at 4x and scaled down
CAP, INK = (33, 33, 36), (196, 196, 198, 255)                  # the keys and their printed letters
OFF, DIM, ON, AMBER = (50, 52, 51), (34, 130, 96), (84, 232, 172), (255, 176, 48)   # AMBER in the level meters
# The accent: for what plays, runs, counts or waits, for SURE? and for ALL. The user chooses it on SETUP. For each: the cap of a key, its
# letters and lines, the small light on such a key. White letters must stay readable; no red (recording), green or violet (locks).
PALETTE = (("PINK", (232, 53, 140), (255, 106, 178), (255, 200, 228)), ("ORANGE", (182, 93, 4), (255, 150, 50), (255, 214, 150)),
           ("BLUE", (44, 104, 214), (104, 164, 255), (204, 224, 255)), ("GREY", (104, 108, 118), (190, 194, 204), (236, 238, 244)))   # the order of kAccent in the source
ACCENT = int(os.environ.get("STEG_ACCENT", 0))   # this script runs itself once more for each of the other colours, see its end
_, PINK, PINK_LINE, PINK_LIGHT = PALETTE[ACCENT]
VIOLET = (150, 92, 255)   # steps with a lock; colourOf() in the source has the pads
PINK_CAP = dict(cap=PINK, ink=(255, 255, 255, 255))
LIT = (24, 128, 95)   # a chosen key: dark enough for white letters   # lights


def rounded(size, rect, radius):
    m = Image.new("L", size, 0)
    ImageDraw.Draw(m).rounded_rectangle(rect, radius, fill=255)
    return m


def shade(size, top, bottom):   # a vertical blend
    g = Image.linear_gradient("L").resize(size)
    return Image.composite(Image.new("RGBA", size, bottom + (255,)), Image.new("RGBA", size, top + (255,)), g)


def lighter(c, d):
    return tuple(max(0, min(255, v + d)) for v in c[:3])


def key(w, h, text="", size=25, cap=CAP, ink=INK, light=None, glow=False, at=None, tx=None, ty=None, lit=False, frame=(52, 52, 55)):
    """A rubber key in a dark frame. Its letters can be lit from behind (lit), and it can have a small light: a line
    under the text, or a dot at the place `at`."""
    k = K4
    W, H = w * k, h * k
    im = Image.new("RGBA", (W, H), CLEAR)
    big = h > 45
    rim, rad = (4, 12) if big else (2, 8)
    im.paste(frame + (255,), (0, 0), rounded((W, H), (0, 0, W - 1, H - 1), rad * k))                                    # the frame, lit at its lower edge
    e = 0 if frame == (52, 52, 55) else int(1.5 * k)                                                                    # or a coloured line all around
    im.paste((8, 8, 9, 255), (0, 0), rounded((W, H), (e, e, W - 1 - e, H - int(1.5 * k)), rad * k - e))
    face = (rim * k, rim * k, W - rim * k - 1, H - (rim + 1) * k - 1)
    im.paste(shade((W, H), lighter(cap, 46), lighter(cap, -14)), (0, 0), rounded((W, H), face, (rad - 2) * k))          # the edge of the key
    inner = tuple(v + d * k for v, d in zip(face, (1.5, 1.5, -1.5, -2.5)))
    im.paste(shade((W, H), lighter(cap, 9), lighter(cap, -5)), (0, 0), rounded((W, H), inner, (rad - 3) * k))           # its flat top
    cover = rounded((W, H), face, (rad - 2) * k)
    if light:
        lw, lh = (26, 4) if at is None else (11, 11)
        cx, cy = (w / 2, h - 15) if at is None else at
        rect = tuple(int(v * k) for v in (cx - lw / 2, cy - lh / 2, cx + lw / 2, cy + lh / 2))
        if glow:
            halo = rounded((W, H), tuple(v + d * k for v, d in zip(rect, (-4, -3, 4, 3))), 7 * k).filter(ImageFilter.GaussianBlur(6 * k)).point(lambda v: v * 3 // 4)
            im.paste(light + (255,), (0, 0), ImageChops.multiply(halo, cover))
        im.paste(light + (255,), (0, 0), rounded((W, H), rect, lh * k // 2))
    if text:
        letters = Image.new("L", (W, H), 0)
        ImageDraw.Draw(letters).text(((tx or w / 2) * k, (ty or h / 2 - 1 - (4 if light and at is None else 0)) * k), text, font=ImageFont.truetype(FONT, size * k), fill=255, anchor="mm", align="center", spacing=2 * k)
        if lit:
            im.paste(ink, (0, 0), ImageChops.multiply(letters.filter(ImageFilter.GaussianBlur(5 * k)).point(lambda v: min(255, v * 5 // 4)), cover))
        im.paste(ink, (0, 0), letters)
    return im.resize((w, h), Image.LANCZOS)


def window(w, h, fill=(12, 13, 15)):
    """A small display set into the panel."""
    k = K4
    W, H = w * k, h * k
    im = Image.new("RGBA", (W, H), CLEAR)
    im.paste((74, 75, 80, 255), (0, 0), rounded((W, H), (0, k, W - 1, H - 1), 6 * k))          # the lower edge catches the light
    im.paste((6, 6, 7, 255), (0, 0), rounded((W, H), (0, 0, W - 1, H - k - 1), 6 * k))
    im.paste(shade((W, H), lighter(fill, -6), lighter(fill, 6)), (0, 0), rounded((W, H), (2 * k, 2 * k, W - 2 * k - 1, H - 2 * k - 1), 5 * k))
    return im.resize((w, h), Image.LANCZOS)


def panel(name, windows):
    """The metal front of a page, with its displays."""
    im = shade((1280, 628), (37, 37, 39), (28, 28, 30))
    grain = Image.effect_noise((1280, 157), 14).resize((1280, 628)).convert("L")               # a fine brushed grain
    im = Image.blend(im, Image.merge("RGBA", (grain, grain, grain, Image.new("L", im.size, 255))), 0.025)
    for x, y, w, h in windows:
        im.alpha_composite(window(w, h), (x, y))
    im.save(os.path.join(ASSETS, name))


def listglass(name, x, y, w, h, pitch, rows):
    """A list as a display, in the glass of the heart monitor: lines part its rows, which begin 4 px below its top. Put into the panel `name`."""
    k = 3
    W, H, e = w * k, h * k, 5 * k
    im = Image.new("RGBA", (W, H), CLEAR)
    im.paste((92, 94, 98, 255), (0, 0), rounded((W, H), (0, k, W - 1, H - 1), 11 * k))
    im.paste((5, 5, 6, 255), (0, 0), rounded((W, H), (0, 0, W - 1, H - k - 1), 11 * k))
    im.paste((46, 47, 50, 255), (0, 0), rounded((W, H), (k, k, W - k - 1, H - 2 * k - 1), 10 * k))
    screen = shade((W, H), (3, 20, 14), (5, 33, 23))
    d = ImageDraw.Draw(screen)
    part = 4 if pitch > 50 else 3
    step = pitch / part
    for i in range(int(w / step) + 1):
        d.line(((14 + i * step) * k, 0, (14 + i * step) * k, H), fill=(6, 35, 25, 255), width=k - 1)
    for i in sorted(range(rows * part + 1), key=lambda i: i % part == 0):
        d.line((0, (4 + i * step) * k, W, (4 + i * step) * k), fill=(18, 88, 62, 255) if i % part == 0 else (6, 35, 25, 255), width=k if i % part == 0 else k - 1)
    shine = Image.new("L", (W, H), 0)
    d = ImageDraw.Draw(shine)
    d.polygon(((W * .62, 0), (W * .80, 0), (W * .80 - H * .5, H), (W * .62 - H * .5, H)), fill=7)
    d.rectangle((0, 0, W, e + k), fill=30)
    screen.paste((255, 255, 255, 255), (0, 0), shine)
    im.paste(screen, (0, 0), rounded((W, H), (e, e, W - e - 1, H - e - 1), 7 * k))
    front = Image.open(os.path.join(ASSETS, name)).convert("RGBA")
    front.alpha_composite(im.resize((w, h), Image.LANCZOS), (x, y))
    front.save(os.path.join(ASSETS, name))


def listband(w, h):   # the chosen row of such a list, as wide as the glass
    k = 3
    size = (w * k, h * k)
    im = Image.new("RGBA", size, ON + (0,))
    line = rounded(size, (2 * k, 2 * k, (w - 2) * k - 1, (h - 2) * k), 5 * k)
    im.putalpha(ImageChops.lighter(line, line.filter(ImageFilter.GaussianBlur(3 * k)).point(lambda v: v * 2 // 5)))
    im.paste((22, 104, 76, 255), (0, 0), rounded(size, (int(3.5 * k), int(3.5 * k), int((w - 3.5) * k) - 1, int((h - 3.5) * k)), 4 * k))
    return im.resize((w, h), Image.LANCZOS)


def strip(name, frames):
    w, h = frames[0].size
    im = Image.new("RGBA", (w, h * len(frames)), CLEAR)
    for i, f in enumerate(frames):
        im.paste(f, (0, i * h))
    im.save(os.path.join(ASSETS, name))


def button(name, w, h, text, size=26, **more):
    strip(name, [key(w, h, text, size, **more)])


def row(number, light, glow, **more):   # one drum in the list: a flat key with a light and its number
    return key(430, 37, str(number), 20, light=light, glow=glow, at=(17, 17), tx=43, **{"ink": (170, 170, 172, 255), **more})


SIX, EIGHT = [466 + 134 * i for i in range(6)], [466, 574, 670, 778, 874, 982, 1078, 1174]   # the columns of TRACKS: six keys of 128, or eight of 90 in four groups; make_skin.py has them too
# TRACKS: the 16 drums in one list (a light = has steps, bright = chosen) ...
tracks = []
panel("panel_tracks.png", [(8, 3, 442, 617), (466, 4, 798, 40)])
for i in range(16):
    y = 8 + 38 * i
    strip("track%d.png" % (i + 1), [row(i + 1, OFF, False), row(i + 1, ON, True)])
    tracks.append({"image": "track%d.png" % (i + 1), "param": "Used %d" % (i + 1), "frames": 2, "x": 14, "y": y, "w": 430, "h": 37})
    strip("track_on%d.png" % (i + 1), [row(i + 1, (255, 246, 220), True, cap=LIT, ink=(255, 255, 255, 255))])
    tracks.append({"image": "track_on%d.png" % (i + 1), "x": 14, "y": y, "w": 430, "h": 37, "visibleWhen": {"param": "Track", "choice": "T%d" % (i + 1)}})
frames = [Image.new("RGBA", (34, 36), CLEAR)]
for c in ((255, 62, 48), (255, 210, 50)):   # a muted drum has a red light, a soloed one a yellow light
    k = K4
    im = Image.new("RGBA", (34 * k, 36 * k), CLEAR)
    spot = lambda r: rounded(im.size, ((17 - r) * k, (17 - r) * k, (17 + r) * k, (17 + r) * k), r * k)
    im.paste(c + (255,), (0, 0), spot(9).filter(ImageFilter.GaussianBlur(4 * k)).point(lambda v: v * 3 // 4))
    im.paste(c + (255,), (0, 0), spot(6.5))
    frames.append(im.resize((34, 36), Image.LANCZOS))
strip("mixof.png", frames)
for i in range(16):
    tracks.append({"image": "mixof.png", "param": "Mix Of %d" % (i + 1), "frames": 3, "x": 14, "y": 8 + 38 * i, "w": 34, "h": 36})
logo = Image.open(os.path.join(HERE, "logo", "steg-logo.png")).convert("RGBA")
logo = logo.crop(logo.getbbox())
LOGO_W = round(111 * logo.width / logo.height)   # as high as the first row of bars
logo.resize((LOGO_W, 111), Image.LANCZOS).save(os.path.join(ASSETS, "logo.png"))
tracks.append({"image": "logo.png", "x": 1042 - LOGO_W // 2, "y": 54, "w": LOGO_W, "h": 111})


def heartbeat(n, frames, w=444, h=111):
    """Picture n of the heart monitor. 0 is the flat line. 1 is the hit itself: the beam is at the top of the peak, and then
    runs on to the right while the line behind it fades."""
    k = 3
    W, H = w * k, h * k
    points = ((0, 0), (.29, 0), (.325, .10), (.36, 0), (.40, 0), (.42, -.12), (.455, 1), (.495, -.42), (.52, 0), (.60, 0), (.655, .22), (.71, 0), (1, 0))   # P, QRS and T
    x0, x1, base, tall = 14 * k, W - 14 * k, H * .62, H * .46
    at = lambda q: next(a[1] + (b[1] - a[1]) * (q - a[0]) / (b[0] - a[0]) for a, b in zip(points, points[1:]) if a[0] <= q <= b[0])
    im = Image.new("RGBA", (W, H), CLEAR)
    edge = 5 * k
    im.paste((92, 94, 98, 255), (0, 0), rounded((W, H), (0, k, W - 1, H - 1), 11 * k))                            # the rim: light from below, dark, then the glass
    im.paste((5, 5, 6, 255), (0, 0), rounded((W, H), (0, 0, W - 1, H - k - 1), 11 * k))
    im.paste((46, 47, 50, 255), (0, 0), rounded((W, H), (k, k, W - k - 1, H - 2 * k - 1), 10 * k))
    glass = rounded((W, H), (edge, edge, W - edge - 1, H - edge - 1), 7 * k)
    screen = shade((W, H), (3, 20, 14), (5, 33, 23))
    d = ImageDraw.Draw(screen)
    for i, x in enumerate(range(edge + 9 * k, W - edge, 14 * k)):
        d.line((x, 0, x, H), fill=(14, 74, 52, 255) if i % 5 == 0 else (8, 46, 33, 255), width=k if i % 5 == 0 else k - 1)
    for i, y in enumerate(range(edge + 5 * k, H - edge, 14 * k)):
        d.line((0, y, W, y), fill=(14, 74, 52, 255) if i % 4 == 2 else (8, 46, 33, 255), width=k if i % 4 == 2 else k - 1)
    lines = Image.new("L", (W, H), 0)
    d = ImageDraw.Draw(lines)
    d.line((x0, base, x1, base), fill=70, width=2 * k)
    if n:
        beam = min(1.0, .455 + (n - 1) * .078)
        old = max(0.0, (n - 7) / (frames - 7.0))     # the whole line goes out after the beam has left
        last = None
        for i in range(601):
            q = i / 600.0
            if q > beam:
                break
            p = (x0 + (x1 - x0) * q, base - at(q) * tall)
            light = 255 * (1 - old) ** 1.4 * (1 - .55 * min(1.0, (beam - q) / .6))
            if last and light > 2 and (at(q) != 0 or light > 70):
                d.line(last + p, fill=int(light), width=3 * k)
                d.ellipse((p[0] - 1.5 * k, p[1] - 1.5 * k, p[0] + 1.5 * k, p[1] + 1.5 * k), fill=int(light))
            last = p
        if beam < 1:
            d.ellipse((last[0] - 4 * k, last[1] - 4 * k, last[0] + 4 * k, last[1] + 4 * k), fill=255)
    small = lines.resize((W // 4, H // 4))
    for radius, much in ((7, 1.5), (2.5, 1.0)):
        halo = small.filter(ImageFilter.GaussianBlur(radius * k / 4)).resize((W, H)).point(lambda v: min(255, int(v * much)))
        screen.paste((40, 214, 140, 255), (0, 0), halo)
    screen.paste((150, 255, 205, 255), (0, 0), lines)
    shine = Image.new("L", (W, H), 0)                                                                           # the light on the glass
    ImageDraw.Draw(shine).polygon(((0, 0), (W * .40, 0), (W * .25, H), (0, H)), fill=15)
    ImageDraw.Draw(shine).polygon(((W * .44, 0), (W * .49, 0), (W * .34, H), (W * .29, H)), fill=11)
    ImageDraw.Draw(shine).rectangle((0, 0, W, edge + 2 * k), fill=34)
    screen.paste((255, 255, 255, 255), (0, 0), shine)
    im.paste(screen, (0, 0), glass)
    return im.resize((w, h), Image.LANCZOS)


BEATS = 20   # kBeatFrames in the source
strip("beat.png", [heartbeat(i, BEATS) for i in range(BEATS)])
tracks.append({"image": "beat.png", "param": "Beat", "frames": BEATS, "x": 820, "y": 171, "w": 444, "h": 111})


# in its corners, in the dots of an old LCD, 5 dots high: a green SONG while the song plays, and a red LIVE. Unlit dots shine through
def lcd(name, rows, ink, light, pale):
    im = Image.new("RGBA", (80, 23), CLEAR)
    lit = Image.new("L", im.size, 0)
    for r, line in enumerate(rows):
        for c, dot in enumerate(line):
            box = (5 + 3 * c, 4 + 3 * r, 6 + 3 * c, 5 + 3 * r)   # 2 x 2 pixels and one between them: sharp on the screen, nothing smoothed
            if dot == "#":
                ImageDraw.Draw(lit).rectangle(box, fill=255)
            elif c > 2 and dot == ".":
                ImageDraw.Draw(im).rectangle(box, fill=pale + (30,))
    glow = Image.new("RGBA", im.size, light + (255,))
    glow.putalpha(lit.filter(ImageFilter.GaussianBlur(2)).point(lambda v: v // 2))
    im = Image.alpha_composite(im, glow)
    im.paste(ink + (255,), (0, 0), lit)
    dim = im.copy()   # it blinks with the beat: bright, dim
    dim.putalpha(im.getchannel("A").point(lambda v: v * 3 // 10))
    strip(name, [Image.new("RGBA", im.size, CLEAR), dim, im])


lcd("songlight.png", [".. .### .##. #...# .###", "## #... #..# ##..# #...", "## .##. #..# #.#.# #.##", ".. ...# #..# #..## #..#", ".. ###. .##. #...# .###"], (112, 255, 190), (40, 230, 140), (90, 255, 180))
lcd("livelight.png", [".. #... ### #...# ####", "## #... .#. #...# #...", "## #... .#. #...# ###.", ".. #... .#. .#.#. #...", ".. #### ### ..#.. ####"], PINK_LINE, PINK, (90, 255, 180))
tracks.append({"image": "songlight.png", "param": "Song Light", "frames": 3, "x": 1165, "y": 185, "w": 80, "h": 23})
tracks.append({"image": "livelight.png", "param": "Live Light", "frames": 3, "x": 836, "y": 185, "w": 80, "h": 23})
# ... and the bars of the chosen drum: behind its end, inside without steps, with steps, playing, shown
BAR_H = 111   # two rows of bars, below them the keys UNDO, REDO, CLEAR ALL in the same columns
strip("bar.png", [key(80, BAR_H, cap=(27, 27, 29)), key(80, BAR_H, light=DIM, cap=(22, 52, 42)), key(80, BAR_H, light=ON, glow=True, cap=(24, 82, 62)),
                  key(80, BAR_H, light=PINK_LIGHT, glow=True, cap=PINK), key(80, BAR_H, light=(255, 246, 220), glow=True, cap=LIT)])
# the number is at the top, below it a picture of the bar: 16 drums x 16 steps, 2 x 2 pixels and one between them. The places are in
# the key itself, the steps come from a strip with a picture for every pattern of 8 steps (kBarDots1).
im = Image.open(os.path.join(ASSETS, "bar.png")).convert("RGBA")
over = Image.new("RGBA", im.size, CLEAR)
d = ImageDraw.Draw(over)
for frame in range(1, 5):   # not behind the end
    for r in range(16):
        for c in range(16):
            d.rectangle((17 + 3 * c, frame * BAR_H + 35 + 3 * r, 18 + 3 * c, frame * BAR_H + 36 + 3 * r), fill=(255, 255, 255, 24))
Image.alpha_composite(im, over).save(os.path.join(ASSETS, "bar.png"))
im = Image.new("RGBA", (24, 512), CLEAR)
d = ImageDraw.Draw(im)
for n in range(256):
    for c in range(8):
        if n & 128 >> c:
            d.rectangle((3 * c, 2 * n, 3 * c + 1, 2 * n + 1), fill=(178, 255, 222, 255))
im.save(os.path.join(ASSETS, "bardots.png"))
for i in range(8):
    tracks.append({"image": "bar.png", "param": "Bar State %d" % (i + 1), "frames": 5, "x": 466 + 86 * (i % 4), "y": 54 + 117 * (i // 4), "w": 80, "h": BAR_H})
    tracks += [{"image": "bardots.png", "param": "Bar Dots %d" % (32 * i + 2 * r + half + 1), "frames": 256, "x": 483 + 86 * (i % 4) + 24 * half, "y": 89 + 117 * (i // 4) + 3 * r, "w": 24, "h": 2} for r in range(16) for half in range(2)]
# over the key: a pink frame while the shown bar is the one that plays, and two arrows that run around the number of a bar that loops
def arrows(size, cx, cy, w, h, line, head):   # as a mask at 4x; the gaps are at the heads
    k = K4
    m = Image.new("L", size, 0)
    d = ImageDraw.Draw(m)
    d.rounded_rectangle(((cx - w / 2) * k, (cy - h / 2) * k, (cx + w / 2) * k, (cy + h / 2) * k), h / 2 * k, outline=255, width=round(line * k))
    for s, y in ((1, cy - h / 2 + line / 2), (-1, cy + h / 2 - line / 2)):
        x = cx + s * (w / 2 - h / 2 + head * .1)
        a, b = sorted((x - s * head * .5, x + s * head * 1.35))
        d.rectangle((a * k, (y - line) * k, b * k, (y + line) * k), fill=0)
        d.polygon([((x - s * head * .55) * k, (y - head) * k), ((x - s * head * .55) * k, (y + head) * k), ((x + s * head * .85) * k, y * k)], fill=255)
    return m
overs = []
for wide in (None, 38, 50):   # no loop, a number of one or two digits, of three
    for frame in (False, True):
        size = (80 * K4, BAR_H * K4)
        im = Image.new("RGBA", size, CLEAR)
        if frame:
            cap = rounded(size, (0, 0, size[0] - 1, size[1] - 3), 48)
            ring = ImageChops.subtract(cap, rounded(size, (16, 16, size[0] - 17, size[1] - 19), 34))
            glow = ring.filter(ImageFilter.GaussianBlur(14)).point(lambda v: v * 3 // 4)
            im.paste(PINK_LINE + (255,), (0, 0), ImageChops.lighter(ring, ImageChops.multiply(glow, cap)))
        if wide:
            im.paste((255, 255, 255, 255), (0, 0), arrows(size, 40, 17, wide, 20, 1.9, 3.7))
        overs.append(im.resize((80, BAR_H), Image.LANCZOS))
strip("barover.png", overs)
for i in range(8):
    tracks.append({"image": "barover.png", "param": "Bar Over %d" % (i + 1), "frames": 6, "x": 466 + 86 * (i % 4), "y": 54 + 117 * (i // 4), "w": 80, "h": BAR_H})
im = Image.new("RGBA", (30 * K4, 20 * K4), CLEAR)   # beside the word BARS: somewhere bars loop. A tap ends it
im.paste(ON + (255,), (0, 0), arrows(im.size, 15, 10, 24, 12, 1.9, 3.3))
strip("barsloop.png", [Image.new("RGBA", (30, 20), CLEAR), im.resize((30, 20), Image.LANCZOS)])
button("prev.png", 64, 44, "<", 28)
button("next.png", 64, 44, ">", 28)
button("less.png", 50, 44, "-", 30)
button("more.png", 50, 44, "+", 28)
KEYTEXT = 17.75   # all keys of the page TRACKS: as big as the numbers of the bars
for i, name in enumerate(("undo", "redo")):   # dark letters: nothing there to undo
    strip(name + ".png", [key(128, 72, name.upper(), KEYTEXT, ink=(84, 84, 86, 255)), key(128, 72, name.upper(), KEYTEXT)])
    tracks.append({"image": name + ".png", "param": name.capitalize() + " State", "frames": 2, "x": SIX[1 + i], "y": 544, "w": 128, "h": 72})
button("paste.png", 90, 72, "PASTE\nBAR", KEYTEXT)
button("copy.png", 90, 72, "COPY\nBAR", KEYTEXT)
strip("stepcopy.png", [key(128, 72, "STEP\nCOPY", KEYTEXT), key(128, 72, "STEP\nCOPY", KEYTEXT, ink=ON + (255,), lit=True)])
tracks.append({"image": "stepcopy.png", "param": "Step Copy", "frames": 2, "x": SIX[4], "y": 462, "w": 128, "h": 72})
for name, text in (("follow", "FOLLOW"), ("fullvel", "FULL VEL")):
    strip(name + ".png", [key(128, 72, text, KEYTEXT), key(128, 72, text, KEYTEXT, ink=ON + (255,), lit=True)])
def area(light):
    """A tray sunk into the metal, for all that the key ALL / TRACK works on: speed, swing and the row of keys below.
    Its edge glows softly: green for one drum, pink for all."""
    k, W, H = K4, 814, 164
    size = (W * k, H * k)
    def shape(d, down=0):   # d = how far inside
        box = lambda x, y, r: rounded(size, (int((x + d) * k), int((y + d + down) * k), int((W - d) * k) - 1, int((H - d + down) * k) - 1), int((r - d) * k))
        return ImageChops.lighter(box(354, 0, 15), box(0, 76, 15))
    im = Image.new("RGBA", size, CLEAR)
    im.paste((92, 93, 98, 255), (0, 0), shape(0.5, 0.5))                                                # the lower edge catches the light
    im.paste((3, 3, 4, 255), (0, 0), shape(0.5, -0.5))                                                  # the upper one lies in the shadow
    ground = shape(1.5)
    im.paste(shade(size, (9, 9, 10), (19, 19, 21)), (0, 0), ground)
    halo = ImageChops.multiply(ImageChops.invert(shape(2.5)).filter(ImageFilter.GaussianBlur(5 * k)), ground)   # light that falls into the tray
    im.paste(light + (255,), (0, 0), halo.point(lambda v: v * 5 // 8))
    im.paste(tuple(v * 3 // 4 for v in light) + (255,), (0, 0), ImageChops.subtract(ground, shape(2.5)))
    return im.resize((W, H), Image.LANCZOS)


RED, YELLOW = (255, 84, 70), (255, 214, 64)   # muted and real recording, soloed
strip("area.png", [area(PINK_LINE), area((52, 190, 136))])
tracks.append({"image": "area.png", "param": "Own Length", "frames": 2, "x": 458, "y": 288, "w": 814, "h": 164})
strip("alltrack.png", [key(90, 72, "ALL", KEYTEXT + 2, ink=PINK_LINE + (255,), lit=True), key(90, 72, "TRACK", KEYTEXT + 2, ink=ON + (255,), lit=True)])   # its word says for whom all in the frame works
strip("live.png", [key(128, 72, "LIVE", KEYTEXT), key(128, 72, "LIVE", KEYTEXT, **PINK_CAP)])
tracks.append({"image": "live.png", "param": "Live", "frames": 2, "x": SIX[0], "y": 544, "w": 128, "h": 72})
# The key for the two layers of Q-Links: make_skin.py puts the second picture on the second layer
button("qlinks1.png", 128, 72, "Q-LINKS\n1 - 16", KEYTEXT)
strip("qlinks2.png", [key(128, 72, "Q-LINKS\n17 - 32", KEYTEXT, ink=ON + (255,), lit=True)])
tracks.append({"image": "qlinks1.png", "x": SIX[5], "y": 462, "w": 128, "h": 72})
for name, text in (("keys1", "1 - 16"), ("keys2", "17 - 32"), ("keys3", "LAYOUT"), ("done", "DONE")):   # and at the top of the page Q-LINKS
    button(name + ".png", 150, 54, text, 24)
    strip(name + "_on.png", [key(150, 54, text, 24, ink=ON + (255,), lit=True)])
button("double.png", 90, 72, "DOUBLE", KEYTEXT)
mixes = []
for state in range(3):   # MUTE | SOLO of the chosen drum
    im = Image.new("RGBA", (262, 72), CLEAR)
    for i, (text, c) in enumerate((("MUTE", RED), ("SOLO", YELLOW))):
        im.alpha_composite(key(128, 72, text, KEYTEXT, ink=c + (255,) if state == i + 1 else INK, lit=state == i + 1), (134 * i, 0))
    mixes.append(im)
strip("mix.png", mixes)
# A small display in the frame of a key, for a number. LENGTH is tapped and turned
def shown(name, w, h, text, lit=False):
    frames = []
    for on in (False, True)[:1 + lit]:
        im = key(w, h).resize((w * K4, h * K4), Image.LANCZOS)
        im.paste((7, 7, 8, 255), (0, 0), rounded(im.size, (5 * K4, 5 * K4, (w - 5) * K4, (h - 7) * K4), 7 * K4))
        letters = Image.new("L", im.size, 0)
        ImageDraw.Draw(letters).text((w * K4 / 2, 19 * K4), text, font=ImageFont.truetype(FONT, 17 * K4), fill=255, anchor="mm")
        if on:
            im.paste(ON + (255,), (0, 0), letters.filter(ImageFilter.GaussianBlur(4 * K4)))
        im.paste((ON if on else (150, 150, 154)) + (255,), (0, 0), letters)
        frames.append(im.resize((w, h), Image.LANCZOS))
    strip(name, frames)
shown("length.png", 90, 72, "LENGTH", True)   # lit: the next pad is the last step
shown("speed.png", 93, 68, "SPEED")
shown("swing.png", 93, 68, "SWING")
shown("bars.png", 166, 72, "BARS")
for name, text in (("midionly", "MIDI\nONLY"), ("classic", "CLASSIC\nPADS"), ("learn", "LEARN\nPADS"), ("padsound", "PAD\nSOUND"), ("tracksound", "TRACK\nSOUND")):
    strip(name + ".png", [key(112, 64, text, 18), key(112, 64, text, 18, ink=ON + (255,), lit=True)])
RED_INK = (255, 84, 70, 255)
RED_CAP, GREEN = dict(cap=(176, 34, 34), ink=(255, 255, 255, 255)), dict(cap=LIT, ink=(255, 255, 255, 255), frame=(84, 232, 172))
# The keys that delete for all drums ask first: "Sure" says which of them is asking
def asking(name, me, w, h, text, size, **more):
    strip(name, [key(w, h, "SURE?", size, **PINK_CAP) if k == me else key(w, h, text, size, **more) for k in range(5)])
strip("clearall.png", [key(90, 72, "CLEAR\n" + who, KEYTEXT) for who in ("ALL", "TRACK")] + [key(90, 72, "SURE?", KEYTEXT, **PINK_CAP)])
asking("clear.png", 2, 90, 72, "CLEAR\nBAR", KEYTEXT)
asking("clearlocks.png", 3, 90, 72, "CLEAR\nLOCKS", KEYTEXT)
button("create.png", 396, 72, "CREATE PATTERN", KEYTEXT, **GREEN)   # this one and ADD TO SONG build the song
button("barsprev.png", 80, 72, "<", 30)
button("barsnext.png", 80, 72, ">", 30)
button("small_less.png", 54, 68, "-", 32)
button("small_more.png", 54, 68, "+", 32)
def put(image, x, y, w, h=72, param=None, frames=1):
    tracks.append({"image": image + ".png", "x": x, "y": y, "w": w, "h": h, **({"param": param, "frames": frames} if param else {})})
for image, x, w in (("barsprev", 466, 80), ("bars", 552, 166), ("barsnext", 724, 80)):   # below the bars they turn
    put(image, x, 288, w)
tracks.append({"image": "barsloop.png", "param": "Loop On", "frames": 2, "x": 672, "y": 297, "w": 30, "h": 20})
for image, x, w in (("small_less", 820, 54), ("speed", 880, 93), ("small_more", 979, 54), ("small_less", 1051, 54), ("swing", 1111, 93), ("small_more", 1210, 54)):
    put(image, x, 296, w, 68)
for i, (image, param, frames) in enumerate((("alltrack", "Own Length", 2), ("length", "Set Length", 2), ("double", None, 1), ("copy", None, 1), ("paste", None, 1), ("clear", "Sure", 5), ("clearlocks", "Sure", 5), ("clearall", "Clear Look", 3))):
    put(image, EIGHT[i], 372, 90, 72, param, frames)
# The keypad for LENGTH lies over the bars and their arrows, on the same keys. It comes last, so that it covers them
im = Image.new("RGBA", (346, 314), CLEAR)
im.paste((14, 14, 15, 255), (0, 0), rounded(im.size, (0, 0, 345, 313), 12))
for i, text in enumerate("12345678"):
    im.alpha_composite(key(80, 111, text, 38, cap=(52, 54, 58)), (4 + 86 * (i % 4), 4 + 117 * (i // 4)))
for i, (text, more) in enumerate((("9", dict(size=38, cap=(52, 54, 58))), ("0", dict(size=38, cap=(52, 54, 58))), ("DEL", dict(size=KEYTEXT)), ("OK", dict(size=28, **GREEN)))):
    im.alpha_composite(key(80, 72, text, **more), (4 + 86 * i, 238))
strip("keypad.png", [Image.new("RGBA", im.size, CLEAR), im])
put("keypad", 462, 50, 346, 314, "Length Keys", 2)
put("mix", SIX[0], 462, 262, 72, "Mix", 3)
put("follow", SIX[2], 462, 128, 72, "Follow", 2)
put("fullvel", SIX[3], 462, 128, 72, "Full Velocity", 2)
put("create", SIX[3], 544, 396)

# LIVE: the drum list as on TRACKS, the switches, the bar as it runs, the two rows of rates, and what to do
panel("panel_live.png", [(8, 3, 442, 617), (466, 4, 798, 40), (466, 404, 798, 114)])
live = [a for a in tracks if a["image"].startswith("track") or a["image"] == "mixof.png"]
LW, LX = 154, [466 + 161 * i for i in range(5)]   # its first row of keys; make_skin.py has them too
strip("liveon.png", [key(LW, 90, "LIVE", 30), key(LW, 90, "LIVE ON", 30, **PINK_CAP)])
strip("live_pads.png", [key(LW, 90, "PADS\nONE TRACK", 20), key(LW, 90, "PADS\n16 TRACKS", 20, ink=ON + (255,), lit=True)])   # what the pads play
strip("live_countin.png", [key(LW, 90, "COUNT-IN\nOFF", 20), key(LW, 90, "COUNT-IN\n4 BEATS", 20, ink=ON + (255,), lit=True)])
strip("metronome.png", [key(LW, 90, "METRONOME", 20), key(LW, 90, "METRONOME", 20, ink=ON + (255,), lit=True)])
button("totracks.png", LW, 90, "< TRACKS", 22)
for n in range(1, 5):   # the beats to go, over the key LIVE
    button("live_count%d.png" % n, LW, 90, str(n), 54, cap=PINK, ink=(255, 255, 255, 255))
live += [{"image": name + ".png", "x": x, "y": 52, "w": LW, "h": 90, **({"param": param, "frames": 2} if param else {})} for x, (name, param) in
         zip(LX, (("liveon", "Live"), ("live_pads", "Live Pads"), ("live_countin", "Live Count-In"), ("metronome", "Live Metronome"), ("totracks", None)))]
live += [{"image": "live_count%d.png" % n, "x": LX[0], "y": 52, "w": LW, "h": 90, "visibleWhen": {"param": "Live Count", "choice": str(n)}} for n in range(1, 5)]
for i in range(16):
    x = 466 + 50 * i
    strip("lamp%d.png" % (i + 1), [key(48, 60, str(i + 1), 16), key(48, 60, str(i + 1), 16, cap=LIT, ink=(255, 255, 255, 255))])
    strip("lamp_on%d.png" % (i + 1), [key(48, 60, str(i + 1), 16, cap=PINK, ink=(255, 255, 255, 255))])
    live += [{"image": "lamp%d.png" % (i + 1), "param": "Step %d" % (i + 1), "frames": 2, "x": x, "y": 150, "w": 48, "h": 60},
             {"image": "lamp_on%d.png" % (i + 1), "x": x, "y": 150, "w": 48, "h": 60, "visibleWhen": {"param": "Playhead", "choice": str(i + 1)}}]
for i, text in enumerate(("OFF", "1/4", "1/8", "1/16", "1/32", "1/8 T", "1/16 T")):   # the choices of Quantize and Note Repeat
    button("rate%d.png" % i, 109, 56, text, 22)
    button("rate_on%d.png" % i, 109, 56, text, 22, cap=LIT, ink=(255, 255, 255, 255), frame=(84, 232, 172))
    for param, y in (("Quantize", 248), ("Note Repeat", 340)):
        live += [{"image": "rate%d.png" % i, "x": 466 + 115 * i, "y": y, "w": 109, "h": 56}, {"image": "rate_on%d.png" % i, "x": 466 + 115 * i, "y": y, "w": 109, "h": 56, "visibleWhen": {"param": param, "choice": text}}]
for name in ("undo", "redo"):
    strip("live_%s.png" % name, [key(128, 84, name.upper(), 20, ink=(84, 84, 86, 255)), key(128, 84, name.upper(), 20)])
button("cleartrack.png", 259, 84, "CLEAR TRACK", 20)
strip("live_fullvel.png", [key(259, 84, "FULL VEL", 20), key(259, 84, "FULL VEL", 20, ink=ON + (255,), lit=True)])
live += [{"image": "live_undo.png", "param": "Undo State", "frames": 2, "x": 466, "y": 528, "w": 128, "h": 84}, {"image": "live_redo.png", "param": "Redo State", "frames": 2, "x": 597, "y": 528, "w": 128, "h": 84},
         {"image": "cleartrack.png", "x": 735, "y": 528, "w": 259, "h": 84}, {"image": "live_fullvel.png", "param": "Full Velocity", "frames": 2, "x": 1004, "y": 528, "w": 259, "h": 84}]

# SOUNDS: the file list, the cursor, and the buttons
panel("panel_sounds.png", [(19, 95, 854, 512), (359, 42, 510, 50), (893, 284, 368, 44), (1000, 334, 261, 54)])
panel("panel.png", [])
strip("row.png", [key(846, 58)])
def icon(kind):   # the pictures in front of folders, kits and samples
    im = Image.new("RGBA", (34 * K4, 34 * K4), CLEAR)
    d = ImageDraw.Draw(im)
    k = K4
    if kind == "folder":
        c = (150, 150, 154, 255)
        d.rounded_rectangle((3 * k, 7 * k, 16 * k, 14 * k), 2 * k, fill=c)
        d.rounded_rectangle((3 * k, 10 * k, 31 * k, 28 * k), 3 * k, fill=c)
    elif kind == "kit":   # a drum kit from the front: two cymbals, two toms, a bass drum
        c, dark = ON + (255,), (18, 60, 46, 255)
        for x, tilt in ((6, 1), (28, -1)):
            d.line((x * k, 8 * k, x * k, 30 * k), fill=c, width=int(1.6 * k))
            d.line(((x - 6) * k, (8 + tilt) * k, (x + 6) * k, (8 - tilt) * k), fill=c, width=int(2.4 * k))
        for x in (9.5, 18):
            d.rounded_rectangle((x * k, 7 * k, (x + 6.5) * k, 13 * k), int(1.5 * k), fill=c)
        d.ellipse((8 * k, 13 * k, 26 * k, 31 * k), fill=c)
        d.ellipse((11 * k, 16 * k, 23 * k, 28 * k), fill=dark)
        d.ellipse((15 * k, 20 * k, 19 * k, 24 * k), fill=c)
    elif kind == "keys":   # an instrument: three white piano keys with two black ones
        c, dark = (196, 196, 198, 255), (24, 24, 26, 255)
        for i in range(3):
            d.rounded_rectangle(((3 + 9.6 * i) * k, 5 * k, (11.8 + 9.6 * i) * k, 29 * k), 2 * k, fill=c)
        for i in range(2):
            d.rectangle(((9.3 + 9.6 * i) * k, 4 * k, (15.1 + 9.6 * i) * k, 19 * k), fill=dark)
    elif kind == "sample":
        for i, h in enumerate((5, 12, 22, 14, 18, 8, 4)):
            x = (4 + i * 4.3) * k
            d.rounded_rectangle((x, (17 - h / 2) * k, x + 2.2 * k, (17 + h / 2) * k), k, fill=(130, 130, 134, 255))
    return im.resize((34, 34), Image.LANCZOS)


strip("kind.png", [icon(k) for k in (None, "folder", "kit", "sample", "keys")])
strip("row_on.png", [key(846, 58, cap=LIT)])
sounds = []
for i in range(8):
    sounds.append({"image": "row.png", "x": 23, "y": 100 + 63 * i, "w": 846, "h": 58})
    sounds.append({"image": "row_on.png", "x": 23, "y": 100 + 63 * i, "w": 846, "h": 58, "visibleWhen": {"param": "Cursor", "choice": "R%d" % (i + 1)}})
    sounds.append({"image": "kind.png", "param": "Row Kind %d" % (i + 1), "frames": 5, "x": 40, "y": 111 + 63 * i, "w": 34, "h": 34})
    sounds.append({"image": "covers.png", "param": "Cover %d" % (i + 1), "frames": 128, "x": 35, "y": 107 + 63 * i, "w": 44, "h": 44})
Image.new("RGBA", (44, 44 * 128), CLEAR).save(os.path.join(ASSETS, "covers.png"))   # empty: Steg draws the pictures of the user's expansions into it, see Covers.h
halves = []
for on in (0, 1):   # EXPANSIONS | DRIVES: which of the two is in the list
    im = Image.new("RGBA", (332, 50), CLEAR)
    for i, (text, w) in enumerate((("EXPANSIONS", 190), ("DRIVES", 138))):
        im.alpha_composite(key(w, 50, text, 23, ink=ON + (255,) if i == on else INK, lit=i == on), (194 * i, 0))
    halves.append(im)
strip("listkind.png", halves)
sounds.append({"image": "listkind.png", "param": "List Kind", "frames": 2, "x": 21, "y": 42, "w": 332, "h": 50})


def arrow(im, kind, x, y, colour):   # back = to the left, then up; load = down into a tray. x, y: its centre
    k = K4
    big = im.resize((im.width * k, im.height * k), Image.LANCZOS)
    d = ImageDraw.Draw(big)
    at = lambda *p: [((x + a) * k, (y + b) * k) for a, b in p]
    if kind == "back":
        d.line(at((14, 10), (-5, 10), (-5, -5)), fill=colour, width=4 * k, joint="curve")
        d.polygon(at((-14, -3), (4, -3), (-5, -14)), fill=colour)
    else:
        d.line(at((0, -14), (0, 0)), fill=colour, width=4 * k)
        d.polygon(at((-9, -3), (9, -3), (0, 8)), fill=colour)
        d.line(at((-14, 5), (-14, 14), (14, 14), (14, 5)), fill=colour, width=int(3.5 * k), joint="curve")
    return big.resize(im.size, Image.LANCZOS)


def plain(name, w, h, text, tx=None):   # the buttons of the sound browser. Green letters are only for keys that show a state
    im = key(w, h, text, tx=tx)
    strip(name, [arrow(im, "back", 82, h // 2 - 1, INK) if name == "up.png" else im])


plain("up.png", 368, 60, "FOLDER UP", 200)
plain("pageup.png", 179, 60, "PAGE -")
plain("pagedown.png", 179, 60, "PAGE +")
strip("load.png", [arrow(key(368, 84, "LOAD", 34, cap=LIT, ink=(255, 255, 255, 255), frame=(84, 232, 172), tx=200), "load", 118, 41, (255, 255, 255, 255))])
plain("prev2.png", 179, 60, "TRACK -")
plain("next2.png", 179, 60, "TRACK +")
sounds += [{"image": "up.png", "x": 893, "y": 45, "w": 368, "h": 60}, {"image": "pageup.png", "x": 893, "y": 115, "w": 179, "h": 60},
           {"image": "pagedown.png", "x": 1082, "y": 115, "w": 179, "h": 60}, {"image": "load.png", "x": 893, "y": 195, "w": 368, "h": 84},
           {"image": "prev2.png", "x": 893, "y": 396, "w": 179, "h": 60}, {"image": "next2.png", "x": 1082, "y": 396, "w": 179, "h": 60}]


# RECORD: the drums as on TRACKS, on the right the input, the picture of the sound, and what to do with it
panel("panel_record.png", [(8, 3, 442, 617), (466, 4, 798, 40), (466, 92, 798, 186), (466, 384, 798, 236)])
records = [dict(a) for a in tracks if a["image"].startswith(("track", "mixof"))]
frames = []
for lit_to in range(25):   # the level: 24 lights of 2 dB, the last two are red
    im = Image.new("RGBA", (798 * 2, 14 * 2), CLEAR)
    for i in range(24):
        c = ((255, 62, 48) if i > 21 else (60, 214, 148)) if i < lit_to else (38, 40, 41)
        ImageDraw.Draw(im).rounded_rectangle((i * 66.5 + 2, 4, i * 66.5 + 62, 24), 5, fill=c + (255,))
    frames.append(im.resize((798, 14), Image.LANCZOS))
strip("meter.png", frames)
records += [{"image": "meter.png", "param": "Meter " + side, "frames": 25, "x": 466, "y": 52 + 18 * i, "w": 798, "h": 14} for i, side in enumerate(("Left", "Right"))]
frames = []
for n in range(48):   # one column of the picture: outside Start and End, inside, and where it plays or records now
    im = Image.new("RGBA", (8 * K4, 176 * K4), CLEAR)
    tall = max(1.5, n % 16 / 15 * 84)
    c = ((70, 84, 78), (84, 232, 172), (255, 246, 220))[n // 16]
    if n // 16 == 2:
        ImageDraw.Draw(im).rectangle((3 * K4, 0, 5 * K4, 176 * K4), fill=c + (110,))
    ImageDraw.Draw(im).rounded_rectangle((1 * K4, (88 - tall) * K4, 7 * K4 - 1, (88 + tall) * K4), 2 * K4, fill=c + (255 if n % 16 or n // 16 else 120,))
    frames.append(im.resize((8, 176), Image.LANCZOS))
strip("column.png", frames)
records += [{"image": "column.png", "param": "Column %d" % (i + 1), "frames": 48, "x": 481 + 8 * i, "y": 97, "w": 8, "h": 176} for i in range(96)]
REC_KEYS = (("rec", 466, 150), ("recplay", 622, 150), ("reccrop", 778, 117), ("recnorm", 901, 117), ("recundo", 1024, 117), ("recname", 1147, 117))   # the same in make_skin.py
strip("rec.png", [key(150, 84, "REC", 32, ink=RED_INK, frame=(150, 44, 40)), key(150, 84, "WAITING", 25, cap=PINK, ink=(255, 255, 255, 255)),
                  key(150, 84, "STOP", 32, **RED_CAP), key(150, 84, "STOP NOW", 24, **RED_CAP), key(150, 84, "SAVING", 26)])
strip("recplay.png", [key(150, 84, "PLAY", 32), key(150, 84, "STOP", 32, **PINK_CAP)])
strip("recundo.png", [key(117, 84, "UNDO", 24, ink=(84, 84, 86, 255)), key(117, 84, "UNDO", 24), key(117, 84, "REDO", 24)])
button("reccrop.png", 117, 84, "CROP", 24)
button("recnorm.png", 117, 84, "NORMALIZE", 18)
button("recname.png", 117, 84, "NAME", 24)
strip("recmonitor.png", [key(100, 60, "MONITOR", 17), key(100, 60, "MONITOR", 17, ink=ON + (255,), lit=True)])
strip("recauto.png", [key(100, 60, "AUTO\nLEVEL", 17), key(100, 60, "AUTO\nLEVEL", 17, ink=ON + (255,), lit=True)])
records += [{"image": "recmonitor.png", "param": "Monitor State", "frames": 2, "x": 1046, "y": 545, "w": 100, "h": 60}, {"image": "recauto.png", "param": "Auto Level", "frames": 2, "x": 1152, "y": 545, "w": 100, "h": 60}]
for (name, x, w), (param, n) in zip(REC_KEYS, (("Record State", 5), ("Record Plays", 2), (None, 1), (None, 1), ("Record Undo State", 3), (None, 1))):
    records.append({"image": name + ".png", "x": x, "y": 288, "w": w, "h": 84, **({"param": param, "frames": n} if param else {})})

# NAME: a keyboard for the name of the chosen drum's sound; make_skin.py reads the places of its keys from here
panel("panel_name.png", [(17, 8, 926, 70)])
names = []
def name_key(n, text, x, y, w, h=80, size=32, **more):
    strip("name%s.png" % n, [key(w, h, text, size, **more)])
    names.append({"image": "name%s.png" % n, "x": x, "y": y, "w": w, "h": h})
for i, text in enumerate(("Kick", "Snare", "Hat", "Clap", "Perc", "Bass", "Vox", "Loop")):
    name_key(38 + i, text, 17 + 157 * i, 90, 150, 68, 26, cap=(22, 52, 42), ink=(200, 240, 222, 255))
for i, c in enumerate("1234567890QWERTYUIOPASDFGHJKL-ZXCVBNM"):
    name_key(i + 1, c, 17 + 125 * (i % 10), 172 + 88 * (i // 10), 118)
name_key("DELETE", "DELETE", 17 + 125 * 7, 172 + 88 * 3, 368, size=27)
name_key("SPACE", "SPACE", 17, 530, 618, 84, 27)
name_key("CLEAR", "CLEAR", 642, 530, 243, 84, 27)
name_key("OLD", "OLD NAME", 892, 530, 368, 84, 27)
name_key("DONE", "DONE", 955, 8, 305, 70, 28, **GREEN)
# RENAME: the same keyboard for a pattern, with other whole words
pattern_names = names[8:]
for i, text in enumerate(("Intro", "Verse", "Chorus", "Bridge", "Break", "Build", "Drop", "Outro")):
    strip("patname%d.png" % (38 + i), [key(150, 68, text, 26, cap=(22, 52, 42), ink=(200, 240, 222, 255))])
    pattern_names.append({**names[i], "image": "patname%d.png" % (38 + i)})


# M GROUPS: the 8 mute groups on top, below them the 16 drums
panel("panel_groups.png", [])
groups = []
for i in range(8):
    strip("group%d.png" % (i + 1), [key(148, 80, str(i + 1), 32), key(148, 80, str(i + 1), 32, light=ON, glow=True),
                                    key(148, 80, str(i + 1), 32, cap=LIT, ink=(255, 255, 255, 255), frame=(84, 232, 172))])
    groups.append({"image": "group%d.png" % (i + 1), "param": "Group Key %d" % (i + 1), "frames": 3, "x": 23 + 155 * i, "y": 48, "w": 148, "h": 80})
for i in range(16):
    strip("drum%d.png" % (i + 1), [key(302, 94, str(i + 1), 26, cap=c, tx=34, ink=(170, 170, 172, 255) if c != LIT else (255, 255, 255, 255)) for c in (CAP, (22, 52, 42), LIT)])
    groups.append({"image": "drum%d.png" % (i + 1), "param": "Drum State %d" % (i + 1), "frames": 3, "x": 23 + 310 * (i % 4), "y": 150 + 100 * (i // 4), "w": 302, "h": 94})


# SONG: the patterns on the left, the song on the right, below it the chosen part and its mutes
panel("panel_song.png", [(15, 48, 388, 346), (416, 48, 848, 346), (624, 404, 90, 72), (826, 404, 90, 72)])
song = []
def sorted_box(a, b, c, d):
    return min(a, c), min(b, d), max(a, c), max(b, d)
def place(image, x, y, w, h, **more):
    song.append(dict({"image": image, "x": x, "y": y, "w": w, "h": h}, **more))
for name, text in (("back", "<"), ("on", ">")):
    button("list_%s.png" % name, 76, 42, text, 26)
for x in (242, 1103):
    place("list_back.png", x, 2, 76, 42); place("list_on.png", x + 82, 2, 76, 42)
playing = PINK
strip("pat_row.png", [Image.new("RGBA", (376, 54), CLEAR), key(376, 54), key(376, 54, cap=LIT)])
strip("part_row.png", [Image.new("RGBA", (836, 54), CLEAR), key(836, 54), key(836, 54, cap=LIT), key(836, 54, cap=playing), key(836, 54, cap=playing, frame=(84, 232, 172))])
loops = [Image.new("RGBA", (58, 46), CLEAR)]
for on in (0, 1):   # two arrows that go round
    im = key(58, 46, cap=LIT if on else CAP, frame=(84, 232, 172) if on else (52, 52, 55)).resize((58 * K4, 46 * K4), Image.LANCZOS)
    d, k, c = ImageDraw.Draw(im), K4, (255, 255, 255, 255) if on else (150, 150, 152, 255)
    d.rounded_rectangle((16 * k, 14 * k, 42 * k, 31 * k), 8 * k, outline=c, width=3 * k)
    back = im.getpixel((29 * k, 22 * k))
    for x, y, s in ((31, 15.5, 1), (27, 29.5, -1)):
        d.rectangle(sorted_box((x - 5 * s) * k, (y - 3) * k, (x + 1 * s) * k, (y + 3) * k), fill=back)
        d.polygon([((x - 3 * s) * k, (y - 6) * k), ((x - 3 * s) * k, (y + 6) * k), ((x + 5 * s) * k, y * k)], fill=c)
    loops.append(im.resize((58, 46), Image.LANCZOS))
strip("loop.png", loops)
for i in range(6):
    place("pat_row.png", 21, 52 + 57 * i, 376, 54, param="Pattern State %d" % (i + 1), frames=3)
    place("part_row.png", 422, 52 + 57 * i, 836, 54, param="Part State %d" % (i + 1), frames=5)
    place("loop.png", 1194, 56 + 57 * i, 58, 46, param="Part Loop State %d" % (i + 1), frames=3)
button("patrename.png", 388, 68, "RENAME", 24)
place("patrename.png", 15, 556, 388, 68)
button("add.png", 388, 72, "ADD TO SONG", 27, **GREEN)
place("add.png", 15, 404, 388, 72)
for i, name in enumerate(("EDIT", "UPDATE", "DELETE")):   # the frames of Ask: nothing, edit, update, delete, standard, factory
    strip("pat_%s.png" % name.lower(), [key(125, 68, "SURE?", 23, **PINK_CAP) if k == i + 1 else key(125, 68, name, 23) for k in range(6)])
    place("pat_%s.png" % name.lower(), 15 + 131 * i, 484, 125, 68, param="Ask", frames=6)
# what plays with the MPC: the steps on TRACKS or the song. Its words say what is on now
strip("songon.png", [key(150, 72, "PLAY\nTRACKS", 24, ink=ON + (255,), lit=True, frame=(84, 232, 172)), key(150, 72, "PLAY\nSONG", 24, frame=PINK_LINE, **PINK_CAP)])
place("songon.png", 416, 404, 150, 72, param="Song", frames=2)
for name, text, x, w, size in (("less", "-", 572, 50, 34), ("more", "+", 716, 50, 34), ("up", "UP", 976, 80, 22), ("down", "DOWN", 1060, 90, 22), ("remove", "REMOVE", 1154, 110, 22)):
    button("part_%s.png" % name, w, 72, text, size)
    place("part_%s.png" % name, x, 404, w, 72)
place("part_less.png", 774, 404, 50, 72); place("part_more.png", 918, 404, 50, 72)   # its swing
for i in range(16):
    n = dict(tx=20 if i < 9 else 24, ty=21)
    lights = []   # while the song plays: from dim to bright, for a drum that is on and one that is solo
    for shades in (((30, 92, 68), (42, 134, 98), (58, 180, 132), (84, 232, 172), (150, 255, 212)), ((98, 78, 24), (142, 114, 30), (192, 156, 38), (255, 210, 50), (255, 236, 140))):
        for c, a in zip(shades, (0, .2, .5, .8, 1)):
            lights.append(Image.blend(key(102, 68, str(i + 1), 23, light=c, at=(84, 20), **n), key(102, 68, str(i + 1), 23, light=c, at=(84, 20), glow=True, **n), a))
    strip("mute%d.png" % (i + 1), [key(102, 68, cap=(27, 27, 29)), key(102, 68, str(i + 1), 23, light=ON, at=(84, 20), glow=True, **n), key(102, 68, str(i + 1), 23, light=(255, 62, 48), at=(84, 20), glow=True, **n),
                                       key(102, 68, str(i + 1), 23, light=(255, 210, 50), at=(84, 20), glow=True, **n), key(102, 68, str(i + 1), 23, ink=(96, 96, 99, 255), light=(44, 46, 48), at=(84, 20), **n)] + lights)
    place("mute%d.png" % (i + 1), 416 + int(106.6 * (i % 8)), 484 + 72 * (i // 8), 102, 68, param="Mute State %d" % (i + 1), frames=15)


# LAYOUT: the 16 places of a layer on top, below them all parameters (in groups, not in the order of their numbers)
panel("panel_layout.png", [])
PICKS = ["Volume", "Pan", "Velocity", "Tune", "Attack", "Decay", "Start", "End", "Reverse", "Cutoff", "Reso", "Filter Type", "Filter Env", "Env Decay",
         "Drive", "Bits", "Sample Rate", "Send 1", "Send 2", "Send 3", "Bar", "Length", "Ratchets", "Ramp", "Micro Timing", "Probability", "Condition", "Track Speed", "Swing", "Stretch", "FREE"]
NUMBERS = ["FREE", "Bar", "Tune", "Attack", "Decay", "Velocity", "Send 1", "Send 2", "Send 3", "Length", "Ratchets", "Ramp", "Start", "Volume", "Pan", "Cutoff", "Reso",
           "Probability", "Condition", "Filter Type", "Filter Env", "Env Decay", "Drive", "Bits", "Sample Rate", "End", "Reverse", "Micro Timing", "Track Speed", "Swing", "Stretch"]   # as in target() in Steg.cpp


def keys(*images):
    return [{"image": name, "x": 797 + 156 * i, "y": 6, "w": 150, "h": 54} for i, name in enumerate(images)]


def four_keys(on):   # at the top of the two pages Q-LINKS
    out = []
    for i, text in enumerate(("1 - 16", "17 - 32", "LAYOUT", "SETUP")):
        name = "ql_key%d%s.png" % (i + 1, "_on" if i == on else "")
        button(name, 112, 54, text, 22, **(dict(ink=ON + (255,), lit=True) if i == on else {}))
        out.append({"image": name, "x": 797 + 117 * i, "y": 6, "w": 112, "h": 54})
    return out


layout = keys("done.png")
layout[0]["x"] = 1109
strip("laylayer.png", [Image.open(os.path.join(ASSETS, "keys1%s.png" % a)) for a in ("_on", "")])
strip("laylayer2.png", [Image.open(os.path.join(ASSETS, "keys2%s.png" % a)) for a in ("", "_on")])
for i, name in enumerate(("laylayer.png", "laylayer2.png")):
    layout.append({"image": name, "param": "Layout Layer", "frames": 2, "x": 797 + 156 * i, "y": 6, "w": 150, "h": 54})
strip("place.png", [key(150, 84), key(150, 84, cap=LIT, frame=(84, 232, 172))])
for i in range(16):
    layout.append({"image": "place.png", "param": "Place State %d" % (i + 1), "frames": 2, "x": 17 + 157 * (i % 8), "y": 74 + 90 * (i // 8), "w": 150, "h": 84})
    frames = []
    for n in (i + 1, i + 17):   # its number, in both layers
        im = Image.new("RGBA", (60 * K4, 24 * K4), CLEAR)
        ImageDraw.Draw(im).text((0, 12 * K4), str(n), font=ImageFont.truetype(FONT, 19 * K4), fill=(176, 176, 180, 255), anchor="lm")
        frames.append(im.resize((60, 24), Image.LANCZOS))
    strip("number%d.png" % (i + 1), frames)
    layout.append({"image": "number%d.png" % (i + 1), "param": "Layout Layer", "frames": 2, "x": 31 + 157 * (i % 8), "y": 84 + 90 * (i // 8), "w": 60, "h": 24})
for i, name in enumerate(PICKS):
    n = NUMBERS.index(name) + 1
    strip("pick%d.png" % n, [key(150, 58, name, 22), key(150, 58, name, 22, cap=(22, 52, 42), ink=(200, 240, 222, 255)), key(150, 58, name, 22, cap=LIT, ink=(255, 255, 255, 255), frame=(84, 232, 172))])
    layout.append({"image": "pick%d.png" % n, "param": "Pick State %d" % n, "frames": 3, "x": 17 + 157 * (i % 8), "y": 298 + 63 * (i // 8), "w": 150, "h": 58})
button("laysave.png", 410, 62, "SAVE AS MY STANDARD", 24)
layout.append({"image": "laysave.png", "x": 17, "y": 558, "w": 410, "h": 62})
for i, (name, text) in enumerate((("layload", "LOAD MY STANDARD"), ("layfactory", "FACTORY LAYOUT"))):
    strip(name + ".png", [key(410, 62, "SURE?", 24, **PINK_CAP) if k == i + 4 else key(410, 62, text, 24) for k in range(6)])
    layout.append({"image": name + ".png", "param": "Ask", "frames": 6, "x": 435 + 418 * i, "y": 558, "w": 410, "h": 62})
# the same three small, for MPCs with four Q-Links: see the end of make_skin.py
button("laysave_s.png", 150, 54, "SAVE AS MY\nSTANDARD", 17)
for i, (name, text) in enumerate((("layload_s", "LOAD MY\nSTANDARD"), ("layfactory_s", "FACTORY\nLAYOUT"))):
    strip(name + ".png", [key(150, 54, "SURE?", 20, **PINK_CAP) if k == i + 4 else key(150, 54, text, 17) for k in range(6)])

strip("reset.png", [key(370, 60, "SURE?", 24, **PINK_CAP) if k == 4 else key(370, 60, "RESET", 22, ink=PINK_LINE + (255,), frame=tuple(v * 5 // 8 for v in PINK)) for k in range(5)])   # the second tap resets
for i, (name, cap, line, _) in enumerate(PALETTE):   # the accents to choose from; the chosen one has a white frame
    strip("accent%d.png" % (i + 1), [key(88, 60, name, 18, cap=cap, ink=(255, 255, 255, 255), **(dict(frame=(240, 240, 242)) if k == i else {})) for k in range(len(PALETTE))])
# SETUP: six fields, each with its controls on top and what they do below
panel("panel_setup.png", [(x, y, 410, 300) for y in (8, 318) for x in (15, 435, 855)])
im = Image.open(os.path.join(ASSETS, "panel_setup.png"))
for y in (8, 318):
    for x in (15, 435, 855):
        for at in (48, 198):
            im.paste((52, 54, 57, 255), (x + 20, y + at, x + 390, y + at + 1))
im.save(os.path.join(ASSETS, "panel_setup.png"))


# LFO: the 8 LFOs on top with their shapes, below them the chosen one and the list of what they move
import math
WAVES = [lambda f: math.sin(2 * math.pi * f), lambda f: 4 * f if f < 0.25 else 2 - 4 * f if f < 0.75 else 4 * f - 4, lambda f: 2 * f - 1, lambda f: 1 - 2 * f,
         lambda f: 1 if f < 0.5 else -1, lambda f: (0.3, -0.7, 0.9, -0.2, 0.6, -0.9)[min(5, int(f * 6))], lambda f: 2 * math.exp(-5 * f) - 1, lambda f: 2 * math.exp(5 * (f - 1)) - 1]
frames = []
for wave in WAVES:
    w, h, k = 64, 34, K4
    im = Image.new("RGBA", (w * k, h * k), CLEAR)
    points = [((3 + (w - 6) * x / 200) * k, (h / 2 - (h / 2 - 4) * wave(min(x / 200, 0.9999))) * k) for x in range(201)]
    ImageDraw.Draw(im).line(points, fill=(226, 255, 242, 255), width=int(2.6 * k), joint="curve")
    frames.append(im.resize((w, h), Image.LANCZOS))
strip("wave.png", frames)
panel("panel_lfo.png", [(15, 106, 308, 514), (335, 106, 930, 299), (335, 474, 930, 146)])
lfos = []
strip("lfo.png", [key(150, 92), key(150, 92, cap=(22, 52, 42)), key(150, 92, cap=LIT, frame=(84, 232, 172))])
for i in range(8):
    x = 17 + 157 * i
    lfos.append({"image": "lfo.png", "param": "LFO Key %d" % (i + 1), "frames": 3, "x": x, "y": 6, "w": 150, "h": 92})
    lfos.append({"image": "wave.png", "param": "LFO Wave %d" % (i + 1), "frames": 8, "x": x + 72, "y": 14, "w": 64, "h": 34})
strip("mod_row.png", [Image.new("RGBA", (918, 54), CLEAR), key(918, 54), key(918, 54, cap=LIT)])
for i in range(5):
    lfos.append({"image": "mod_row.png", "param": "Mod State %d" % (i + 1), "frames": 3, "x": 341, "y": 111 + 57 * i, "w": 918, "h": 54})
strip("mod_add.png", [key(380, 58, "ADD CONNECTION", 21, **GREEN)])   # as CREATE PATTERN
button("mod_remove.png", 270, 58, "REMOVE", 21)
button("mod_back.png", 128, 58, "<", 28)
button("mod_on.png", 128, 58, ">", 28)
for name, x, w in (("add", 335, 380), ("remove", 723, 270), ("back", 1001, 128), ("on", 1137, 128)):
    lfos.append({"image": "mod_%s.png" % name, "x": x, "y": 410, "w": w, "h": 58})


# AUTO: the curves at the left, the chosen one at the right over its whole length, below it what can be done with it; and ADD, where a parameter is chosen
AX, AY, AW, AH = 396, 92, 864, 280   # where the curve is; the same in make_skin.py
panel("panel_auto.png", [(8, 4, 364, 378), (8, 390, 364, 62), (384, 4, 884, 40), (384, 50, 884, 340)])
im = Image.open(os.path.join(ASSETS, "panel_auto.png"))
d = ImageDraw.Draw(im)
for i in range(33):
    x = AX + i * AW // 32
    d.line((x, AY - (8 if i % 4 == 0 else 0), x, AY + AH), fill=(64, 70, 68, 255) if i % 4 == 0 else (30, 34, 33, 255), width=1)
for i in range(5):
    d.line((AX, AY + i * AH // 4, AX + AW, AY + i * AH // 4), fill=(40, 45, 44, 255), width=1)
im.save(os.path.join(ASSETS, "panel_auto.png"))
HEIGHTS = 57   # kAuHeights in the source; 57 x 280 px stay under the 16384 px that a strip may have
def column(w, h, n, of, line):   # one column of a curve: a line at its height, and its light below
    im = Image.new("RGBA", (w, h), CLEAR)
    if n:
        y = round((h - line) * (1 - (n - 1) / (of - 2)))
        below = h - y - line
        if below > 0:
            ramp = Image.linear_gradient("L").resize((w, h)).point(lambda v: 92 - v * 66 // 255)
            im.paste(Image.merge("RGBA", (Image.new("L", (w, h), 52), Image.new("L", (w, h), 190), Image.new("L", (w, h), 136), ramp)).crop((0, 0, w, below)), (0, y + line))
        ImageDraw.Draw(im).rectangle((0, y, w - 1, y + line - 1), fill=ON + (255,))
    return im
strip("au_col.png", [column(6, AH, n, HEIGHTS, 5) for n in range(HEIGHTS)])
strip("au_mini.png", [column(8, 40, n, 17, 2) for n in range(17)])
for name, h, colour in (("au_lock.png", 12, VIOLET), ("au_band.png", 5, ON)):   # 8 columns: where a step has a lock of its own; which bar the Q-Links turn
    im = Image.new("RGBA", (48, h * 256), CLEAR)
    d = ImageDraw.Draw(im)
    for n in range(256):
        for c in range(8):
            if n & 128 >> c:
                d.rectangle((6 * c, n * h, 6 * c + 5, n * h + h - 1), fill=colour + (255,))
    im.save(os.path.join(ASSETS, name))
frames, wash = [Image.new("RGBA", (96, AH + 8), CLEAR)], [Image.new("RGBA", (96, AH), CLEAR)]
for n in range(32):   # the playhead, and the part that has just been recorded
    im = Image.new("RGBA", (96, AH + 8), CLEAR)
    d = ImageDraw.Draw(im)
    for r, a in ((4, 26), (3, 46), (2, 80)):
        d.rectangle((3 * n + 1 - r, 0, 3 * n + 1 + r, AH + 8), fill=(255, 255, 255, a))
    d.rectangle((3 * n, 0, 3 * n + 1, AH + 8), fill=(255, 255, 255, 255))
    frames.append(im)
    im = Image.new("RGBA", (96, AH), CLEAR)
    ImageDraw.Draw(im).rectangle((0, 0, 3 * n + 2, AH), fill=(255, 62, 48, 62))
    wash.append(im)
strip("au_play.png", frames)
strip("au_wash.png", wash)
strip("au_clear.png", [Image.new("RGBA", (54, 288), CLEAR)] * 2)   # nothing to see: here the finger draws
def counts(n):   # the count-in, large
    im = Image.new("RGBA", (372 * 2, 256 * 2), CLEAR)
    if n:
        d = ImageDraw.Draw(im)
        d.rounded_rectangle((3, 3, 740, 508), 44, fill=(10, 11, 12, 236), outline=(255, 84, 70, 255), width=6)
        d.text((372, 66), "COUNT-IN" if n < 5 else "WAITS FOR THE START", font=ImageFont.truetype(FONT, 44), fill=(255, 84, 70, 255), anchor="mm")
        if n < 5:
            d.text((372, 248), str(n), font=ImageFont.truetype(FONT, 300), fill=(236, 236, 238, 255), anchor="mm")
        else:
            d.ellipse((322, 200, 422, 300), fill=(255, 84, 70, 255))
        d.text((372, 456), "Then turn Q-Link 1", font=ImageFont.truetype(FONT, 40), fill=(210, 210, 214, 255), anchor="mm")
    return im.resize((372, 256), Image.LANCZOS)
strip("au_big.png", [counts(n) for n in range(6)])
strip("au_row.png", [Image.new("RGBA", (352, 62), CLEAR), key(352, 62), key(352, 62, cap=LIT, frame=(84, 232, 172)), key(352, 62)])
strip("au_on.png", [Image.new("RGBA", (44, 44), CLEAR), key(44, 44, light=(60, 62, 64), at=(22, 21)), key(44, 44, light=ON, glow=True, at=(22, 21))])
GLOW = dict(ink=ON + (255,), lit=True)
autos = []
def auto(image, x, y, w, h, param=None, frames=1, to=None):
    (autos if to is None else to).append({"image": image, "x": x, "y": y, "w": w, "h": h, **({"param": param, "frames": frames} if param else {})})
for i in range(5):
    y = 48 + 66 * i
    auto("au_row.png", 14, y, 352, 62, "Auto Row State %d" % (i + 1), 4)
    auto("au_on.png", 22, y + 8, 44, 44, "Auto Row On %d" % (i + 1), 3)
    for c in range(14):
        auto("au_mini.png", 246 + 8 * c, y + 10, 8, 40, "Auto Mini %d" % (14 * i + c + 1), 17)
for i in range(9):
    auto("au_wash.png", AX + 96 * i, AY, 96, AH, "Auto Wash %d" % (i + 1), 33)
for i in range(144):
    auto("au_col.png", AX + 6 * i, AY, 6, AH, "Auto Column %d" % (i + 1), HEIGHTS)
for i in range(18):
    auto("au_lock.png", AX + 48 * i, AY + AH - 12, 48, 12, "Auto Lock %d" % (i + 1), 256)
    auto("au_band.png", AX + 48 * i, AY - 8, 48, 5, "Auto Band %d" % (i + 1), 256)
for i in range(9):
    auto("au_play.png", AX + 96 * i, AY - 8, 96, AH + 8, "Auto Play %d" % (i + 1), 33)
auto("au_big.png", 642, 104, 372, 256, "Auto Counts", 6)
button("au_add.png", 178, 72, "ADD", 25, **GREEN)
strip("au_learn.png", [key(178, 72, "LEARN", 21), key(178, 72, "LEARN", 21, ink=PINK_LINE + (255,), lit=True)])
button("au_clearcurve.png", 178, 72, "CLEAR\nCURVE", 18)
button("au_remove.png", 178, 72, "REMOVE", 20)
for image, x, y, w, h, more in (("au_add.png", 8, 462, 178, 72, ()), ("au_learn.png", 194, 462, 178, 72, ("Auto Learn", 2)), ("au_clearcurve.png", 8, 544, 178, 72, ()), ("au_remove.png", 194, 544, 178, 72, ())):
    auto(image, x, y, w, h, *more)
strip("au_pattern.png", [key(212, 62, "PATTERN", 20, **GLOW), key(212, 62, "PATTERN", 20)])
strip("au_song.png", [key(212, 62, "SONG", 20), key(212, 62, "SONG", 20, **GLOW)])
button("au_prev.png", 104, 62, "<", 27)
button("au_next.png", 104, 62, ">", 27)
frames = []
for on in (False, True):   # tapped, it shows this bar alone
    im = key(220, 62).resize((220 * K4, 62 * K4), Image.LANCZOS)
    im.paste((7, 7, 8, 255), (0, 0), rounded(im.size, (5 * K4, 5 * K4, 215 * K4, 55 * K4), 7 * K4))
    ImageDraw.Draw(im).text((110 * K4, 18 * K4), "ZOOM: TAP AGAIN FOR ALL" if on else "Q-LINKS TURN   (TAP: ZOOM)", font=ImageFont.truetype(FONT, 14 * K4), fill=(ON if on else (150, 150, 154)) + (255,), anchor="mm")
    frames.append(im.resize((220, 62), Image.LANCZOS))
strip("au_where.png", frames)
strip("au_rec.png", [key(212, 72, "REC", 25, ink=RED + (255,), lit=True), key(212, 72, "STOP REC", 23, **RED_CAP), key(212, 72, "STOP REC", 23, **RED_CAP)])
strip("au_countin.png", [key(212, 72, "COUNT-IN\nOFF", 18), key(212, 72, "COUNT-IN\n4 BEATS", 18, **GLOW)])
strip("au_pass.png", [key(216, 72, "ROUND AND\nROUND", 18), key(216, 72, "ONE PASS", 20, **GLOW)])
button("au_smooth.png", 216, 72, "SMOOTH", 20)
button("au_copy.png", 216, 72, "COPY BAR", 20)
button("au_paste.png", 216, 72, "PASTE BAR", 20)
for name in ("undo", "redo"):
    strip("au_%s.png" % name, [key(212, 72, name.upper(), 20, ink=(84, 84, 86, 255)), key(212, 72, name.upper(), 20)])
for image, x, y, w, h, *more in (("au_pattern.png", 384, 399, 212, 62, "Auto Scope", 2), ("au_song.png", 604, 399, 212, 62, "Auto Scope", 2), ("au_prev.png", 828, 399, 104, 62), ("au_where.png", 938, 399, 220, 62, "Auto Zoom", 2), ("au_next.png", 1164, 399, 104, 62),
                                 ("au_rec.png", 384, 470, 212, 72, "Auto Record State", 3), ("au_countin.png", 604, 470, 212, 72, "Auto Count-In", 2), ("au_pass.png", 828, 470, 216, 72, "Auto One Pass", 2), ("au_smooth.png", 1052, 470, 216, 72),
                                 ("au_undo.png", 384, 548, 212, 72, "Undo State", 2), ("au_redo.png", 604, 548, 212, 72, "Redo State", 2), ("au_copy.png", 828, 548, 216, 72), ("au_paste.png", 1052, 548, 216, 72)):
    auto(image, x, y, w, h, *more)
panel("panel_add.png", [(8, 6, 1060, 44)])
adds = []
button("au_done.png", 190, 50, "BACK", 21)
auto("au_done.png", 1078, 4, 190, 50, to=adds)
for i, name in enumerate(("TRACK", "TRACK MIXER", "PUNCH", "COMP / LIMIT", "LFO", "GROOVE, VOLUME")):
    strip("au_kind%d.png" % i, [key(204, 62, name, 19), key(204, 62, name, 19, **GREEN)])
    auto("au_kind%d.png" % i, 8 + 212 * i, 62, 204, 62, "Auto Kind State %d" % (i + 1), 2, adds)
for i in range(16):   # the drums, eight and eight
    x, y = 8 + 152 * (i // 8), 196 + 53 * (i % 8)
    strip("au_drum%d.png" % i, [key(146, 50, str(i + 1), 18, ink=(150, 150, 154, 255), tx=22), key(146, 50, str(i + 1), 18, tx=22, cap=LIT, ink=(255, 255, 255, 255), frame=(84, 232, 172))])
    auto("au_drum%d.png" % i, x, y, 146, 50, "Auto Track State %d" % (i + 1), 2, adds)
for i, name in enumerate(("ALL", "SEVERAL")):   # one curve for more than one track
    strip("au_many%d.png" % i, [key(146, 58, name, 19), key(146, 58, name, 19, **GREEN)])
    auto("au_many%d.png" % i, 8 + 152 * i, 134, 146, 58, "Auto %s State" % name.title(), 2, adds)
strip("au_pick.png", [Image.new("RGBA", (232, 64), CLEAR), key(232, 64), key(232, 64, cap=(22, 52, 42), light=ON, glow=True, at=(16, 31)), key(232, 64, cap=LIT, frame=(84, 232, 172))])
for i in range(28):
    auto("au_pick.png", 322 + 238 * (i % 4), 134 + 69 * (i // 4), 232, 64, "Auto Pick State %d" % (i + 1), 4, adds)


# BEATS: the styles, the beats of the chosen style, and what to do with one
panel("panel_beats.png", [(15, 48, 322, 574), (884, 4, 380, 44), (884, 52, 380, 38)])
listglass("panel_beats.png", 349, 48, 522, 574, 57, 10)
beats = []
strip("btstyle_row.png", [key(310, 54, cap=(27, 27, 29)), key(310, 54), key(310, 54, cap=LIT), key(310, 54, cap=LIT)])
strip("bt_row.png", [Image.new("RGBA", (512, 57), CLEAR)] * 2 + [listband(512, 57)] * 2)   # none, there, chosen, playing: STOP shows that it plays
for i in range(10):
    beats += [{"image": "btstyle_row.png", "param": "Style State %d" % (i + 1), "frames": 4, "x": 21, "y": 52 + 57 * i, "w": 310, "h": 54},
              {"image": "bt_row.png", "param": "Beat State %d" % (i + 1), "frames": 4, "x": 354, "y": 52 + 57 * i, "w": 512, "h": 57}]
button("bt_back.png", 76, 42, "<", 26)
button("bt_on.png", 76, 42, ">", 26)
beats += [{"image": "bt_%s.png" % n, "x": x, "y": 3, "w": 76, "h": 42} for n, x in (("back", 179), ("on", 259), ("back", 713), ("on", 793))]
strip("bt_play.png", [key(380, 76, "PLAY", 30), key(380, 76, "STOP", 30, cap=PINK, ink=(255, 255, 255, 255))])
loads = [arrow(key(380, 84, text, 32, tx=212, **more), "load", 96 if k == 1 else 70, 41, (255, 255, 255, 255)) for k, (text, more) in enumerate((("LOAD ON TRACKS", GREEN), ("SURE?", PINK_CAP), ("LOAD ON TRACKS", GREEN)))]
strip("bt_load.png", loads)
button("bt_new.png", 380, 66, "CREATE PATTERN", 26, **GREEN)
button("bt_save.png", 380, 66, "SAVE TRACKS AS BEAT", 26)
button("bt_rename.png", 186, 60, "RENAME", 24)
strip("bt_delete.png", [key(186, 60, "SURE?", 24, **PINK_CAP) if k == 2 else key(186, 60, "DELETE", 24) for k in range(3)])
beats += [{"image": "bt_play.png", "param": "Beat Plays", "frames": 2, "x": 884, "y": 98, "w": 380, "h": 76}, {"image": "bt_load.png", "param": "Beat Ask", "frames": 3, "x": 884, "y": 182, "w": 380, "h": 84},
          {"image": "bt_new.png", "x": 884, "y": 274, "w": 380, "h": 66}, {"image": "bt_save.png", "x": 884, "y": 386, "w": 380, "h": 66},
          {"image": "bt_rename.png", "x": 884, "y": 460, "w": 186, "h": 60}, {"image": "bt_delete.png", "param": "Beat Ask", "frames": 3, "x": 1078, "y": 460, "w": 186, "h": 60}]

# GROOVE: the 16 drums with how much of the groove each gets, the list of grooves, and the 16 steps of the chosen one
STEP_X = [469 + int(49.6 * i) for i in range(16)]   # the same in make_skin.py
panel("panel_groove.png", [(8, 3, 442, 617), (466, 48, 206, 220), (968, 152, 296, 38), (466, 302, 798, 146), (466, 482, 798, 110)])
listglass("panel_groove.png", 678, 48, 280, 220, 42, 5)
im = Image.open(os.path.join(ASSETS, "panel_groove.png"))
d = ImageDraw.Draw(im)
for i, x in enumerate(STEP_X):
    if i % 4 == 0:   # the beats of the bar are a little lighter
        im.alpha_composite(Image.new("RGBA", (47, 138), (255, 255, 255, 13)), (x, 306))
        im.alpha_composite(Image.new("RGBA", (47, 102), (255, 255, 255, 13)), (x, 486))
    d.text((x + 23, 606), str(i + 1), font=ImageFont.truetype(FONT, 21), fill=(226, 255, 242, 255) if i % 4 == 0 else (140, 140, 144, 255), anchor="mm")
im.save(os.path.join(ASSETS, "panel_groove.png"))
grooves = [dict(a) for a in tracks if a["image"].startswith(("track", "mixof"))]
frames = []
for n in range(101):   # a drum's depth: a small fader as wide as its value
    im = Image.new("RGBA", (124 * 2, 31 * 2), CLEAR)
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((2, 4, 245, 57), 9, fill=(12, 13, 15, 255), outline=(74, 75, 80, 255), width=2)
    if n:
        d.rounded_rectangle((6, 8, 6 + max(10, int(2.35 * n)), 53), 6, fill=(24, 112, 84, 255))
        d.rounded_rectangle((6 + max(10, int(2.35 * n)) - 7, 8, 6 + max(10, int(2.35 * n)), 53), 3, fill=ON + (255,))
    frames.append(im.resize((124, 31), Image.LANCZOS))
strip("gr_depth.png", frames)
frames = []
for n in range(-50, 51):   # velocity: a bar up or down from the middle
    im = Image.new("RGBA", (47 * 2, 138 * 2), CLEAR)
    d = ImageDraw.Draw(im)
    d.line((10, 138, 83, 138), fill=(110, 112, 116, 255), width=2)
    if n:
        a, b = sorted((138, 138 - n * 2.6))
        d.rounded_rectangle((20, a, 73, b), 5, fill=((84, 232, 172) if n > 0 else (34, 130, 96)) + (255,))
    y = 138 - n * 2.6
    d.rounded_rectangle((14, y - 4, 79, y + 4), 4, fill=(255, 246, 220, 255))
    frames.append(im.resize((47, 138), Image.LANCZOS))
strip("gr_vel.png", frames)
frames = []
for n in range(-50, 51):   # timing: a mark left or right of its place
    im = Image.new("RGBA", (47 * 2, 102 * 2), CLEAR)
    d = ImageDraw.Draw(im)
    d.line((47, 12, 47, 191), fill=(110, 112, 116, 255), width=2)
    x = 47 + n * .76
    if n:
        a, b = sorted((47, x))
        d.rectangle((a, 92, b, 111), fill=(24, 112, 84, 255))
    d.rounded_rectangle((x - 5, 22, x + 5, 181), 5, fill=((255, 246, 220) if n == 0 else ON) + (255,))
    frames.append(im.resize((47, 102), Image.LANCZOS))
strip("gr_time.png", frames)
strip("gr_style.png", [key(196, 38, cap=(27, 27, 29)), key(196, 38), key(196, 38, cap=LIT), key(196, 38, cap=LIT)])
strip("gr_row.png", [Image.new("RGBA", (270, 42), CLEAR)] * 2 + [listband(270, 42)] * 2)
grooves += [{"image": "gr_row.png", "param": "Groove State %d" % (i + 1), "frames": 4, "x": 683, "y": 52 + 42 * i, "w": 270, "h": 42} for i in range(5)]
grooves += [{"image": "gr_style.png", "param": "Groove Style State %d" % (i + 1), "frames": 4, "x": 471, "y": 53 + 42 * i, "w": 196, "h": 38} for i in range(5)]
button("gr_back.png", 50, 42, "<", 24)
button("gr_on.png", 50, 42, ">", 24)
button("gr_new.png", 166, 42, "NEW GROOVE", 22, **GREEN)
strip("gr_save.png", [key(122, 92, text, 21, **GREEN) for text in ("SAVE", "SAVE\nAS NEW")])
strip("gr_delete.png", [key(146, 46, "DELETE", 20), key(146, 46, "SURE?", 20, **PINK_CAP)])
button("gr_rename.png", 146, 46, "RENAME", 20)
grooves += [{"image": "gr_%s.png" % n, "x": x, "y": 3, "w": 50, "h": 42} for n, x in (("back", 568), ("on", 622), ("back", 852), ("on", 906))]
grooves += [{"image": "gr_new.png", "x": 680, "y": 3, "w": 166, "h": 42}, {"image": "gr_save.png", "param": "Groove Save New", "frames": 2, "x": 1142, "y": 4, "w": 122, "h": 92},
            {"image": "gr_rename.png", "x": 968, "y": 101, "w": 146, "h": 46}, {"image": "gr_delete.png", "param": "Groove Ask", "frames": 2, "x": 1118, "y": 101, "w": 146, "h": 46}]
for i, text in enumerate(("DEPTH", "VELOCITY", "TIMING")):   # what the 16 Q-Links turn: that one is lit
    strip("gr_turn%d.png" % i, [key(96, 50, text, 18, **(dict(ink=ON + (255,), lit=True) if on == i else {})) for on in range(3)])
    grooves.append({"image": "gr_turn%d.png" % i, "param": "Groove Turn", "frames": 3, "x": 968 + 100 * i, "y": 216, "w": 96, "h": 50})


# MIXER: 16 channels, twice: for the Q-Links of the volumes and of the sends. PUNCH and COMP are its other two pages.
MX, MY, MP = 16, 78, 4   # where the first channel is, how far apart they are
panel("panel_mixer.png", [(MX + MY * i, 6, 74, 516) for i in range(16)])
im = Image.open(os.path.join(ASSETS, "panel_mixer.png"))
d = ImageDraw.Draw(im)
for i in range(16):
    x = MX + MY * i
    d.text((x + 37, 22), str(i + 1), font=ImageFont.truetype(FONT, 21), fill=ON + (255,), anchor="mm")
    d.text((x + 37, 316), "PUNCH", font=ImageFont.truetype(FONT, 15), fill=(150, 150, 154, 255), anchor="mm")
im.save(os.path.join(ASSETS, "panel_mixer.png"))
frames = []
for n in (i * 100 / 76 for i in range(77)):   # a fader: 0 dB is a line at 60 of 66 dB; 77 pictures keep the strip under 16384 px
    im = Image.new("RGBA", (44 * 2, 212 * 2), CLEAR)
    d = ImageDraw.Draw(im)
    for db in (0, -10, -20, -30, -40, -50):
        y = 390 - (db + 60) / 66 * 356
        d.line((8, y, 80, y), fill=(150, 152, 156, 255) if db == 0 else (62, 63, 67, 255), width=2)
    d.rounded_rectangle((38, 24, 50, 400), 6, fill=(4, 4, 5, 255), outline=(70, 71, 76, 255), width=2)
    y = 390 - n * 3.56
    if n:
        d.rounded_rectangle((41, y, 47, 396), 3, fill=(34, 130, 96, 255))
    d.rounded_rectangle((8, y - 24, 80, y + 24), 9, fill=(8, 8, 9, 255))
    d.rounded_rectangle((10, y - 22, 78, y + 20), 8, fill=(74, 75, 80, 255))
    d.rounded_rectangle((12, y - 18, 76, y + 18), 7, fill=(48, 49, 53, 255))
    d.rounded_rectangle((14, y - 3, 74, y + 3), 3, fill=ON + (255,))
    frames.append(im.resize((44, 212), Image.LANCZOS))
strip("mx_fader.png", frames)
frames = []
for n in range(25):   # its level, 2 dB each
    im = Image.new("RGBA", (14, 170), CLEAR)
    d = ImageDraw.Draw(im)
    for k in range(24):
        y = 168 - 7 * k - 5
        c = (255, 84, 70) if k >= 23 else AMBER if k >= 20 else ON
        d.rectangle((1, y, 12, y + 4), fill=(c if k < n else tuple(v // 7 + 8 for v in c)) + (255,))
    frames.append(im)
strip("mx_meter.png", frames)
frames = []
for n in range(101):
    im = Image.new("RGBA", (66 * 2, 34 * 2), CLEAR)
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((2, 4, 129, 63), 9, fill=(12, 13, 15, 255), outline=(74, 75, 80, 255), width=2)
    if n:
        w = 6 + max(10, int(1.2 * n))
        d.rounded_rectangle((6, 8, w, 59), 6, fill=(24, 112, 84, 255))
        d.rounded_rectangle((w - 7, 8, w, 59), 3, fill=ON + (255,))
    frames.append(im.resize((66, 34), Image.LANCZOS))
strip("mx_send.png", frames)
strip("mx_none.png", [Image.new("RGBA", (66, 34), CLEAR)] * 2)   # lies on it for the finger
frames = []
for n in range(101):   # PUNCH ALL, from its middle
    im = Image.new("RGBA", (210 * 2, 72 * 2), CLEAR)
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((0, 0, 419, 143), 14, fill=(12, 13, 15, 255), outline=(74, 75, 80, 255), width=2)
    d.text((24, 42), "PUNCH ALL", font=ImageFont.truetype(FONT, 34), fill=(225, 225, 228, 255), anchor="lm")
    d.rounded_rectangle((20, 80, 399, 120), 8, fill=(30, 31, 34, 255))
    x = 210 + int(3.6 * (n - 50))
    if n != 50:
        d.rectangle((min(x, 210), 80, max(x, 210), 120), fill=(24, 112, 84, 255))
    d.rectangle((209, 80, 211, 120), fill=(120, 121, 126, 255))
    d.rounded_rectangle((x - 5, 76, x + 5, 124), 4, fill=ON + (255,))
    frames.append(im.resize((210, 72), Image.LANCZOS))
strip("mx_all.png", frames)
strip("mx_comp.png", [key(66, 46, "COMP", 17), key(66, 46, "COMP", 17, ink=ON + (255,), lit=True)])
strip("mx_mute.png", [key(66, 46, "MUTE", 17), key(66, 46, "MUTE", 17, ink=RED + (255,), lit=True), key(66, 46, "MUTE", 17)])
strip("mx_solo.png", [key(66, 46, "SOLO", 17), key(66, 46, "SOLO", 17), key(66, 46, "SOLO", 17, ink=YELLOW + (255,), lit=True)])
channels = []
for i in range(16):
    x = MX + MY * i
    channels += [{"image": "mx_meter.png", "param": "Mix Meter %d" % (i + 1), "frames": 25, "x": x + 54, "y": 87, "w": 14, "h": 170},
                 {"image": "mx_send.png", "param": "Punch Shown %d" % (i + 1), "frames": 101, "x": x + 4, "y": 330, "w": 66, "h": 34},
                 {"image": "mx_comp.png", "param": "Mix Comp %d" % (i + 1), "frames": 2, "x": x + 4, "y": 370, "w": 66, "h": 46},
                 {"image": "mx_mute.png", "param": "Mix Of %d" % (i + 1), "frames": 3, "x": x + 4, "y": 420, "w": 66, "h": 46},
                 {"image": "mx_solo.png", "param": "Mix Of %d" % (i + 1), "frames": 3, "x": x + 4, "y": 470, "w": 66, "h": 46}]
turns = []   # the four pages of the button
MIXKEYS = (("VOLUME", 130), ("PUNCH LEVEL", 160), ("PUNCH CONFIG", 170), ("COMP / LIMIT", 160))
strip("mx_pads.png", [key(136, 72, "PADS\nSTEPS", 20), key(136, 72, "PADS\nMUTE", 20, ink=ON + (255,), lit=True)])   # what the pads do on these four pages
im = Image.new("RGBA", (230 * 2, 72 * 2), CLEAR)   # a display, not a key: is the compressor on, is the limiter on. Its frame is that of PUNCH ALL
ImageDraw.Draw(im).rounded_rectangle((0, 0, 459, 143), 14, fill=(12, 13, 15, 255), outline=(74, 75, 80, 255), width=2)
strip("mx_state.png", [im.resize((230, 72), Image.LANCZOS)])
for name, text in (("comp", "COMPRESSOR"), ("limit", "LIMITER")):
    frames = []
    for on in (False, True):
        im = Image.new("RGBA", (214 * K4, 30 * K4), CLEAR)
        dot = (12 * K4, 9 * K4, 24 * K4, 21 * K4)
        if on:
            soft = Image.new("RGBA", im.size, ON + (0,))
            ImageDraw.Draw(soft).ellipse((8 * K4, 5 * K4, 28 * K4, 25 * K4), fill=ON + (120,))
            im.alpha_composite(soft.filter(ImageFilter.GaussianBlur(3 * K4)))
        ImageDraw.Draw(im).ellipse(dot, fill=(ON if on else (52, 54, 57)) + (255,))
        ImageDraw.Draw(im).text((40 * K4, 15 * K4), text, font=ImageFont.truetype(FONT, 18 * K4), fill=(225, 225, 228, 255) if on else (110, 110, 114, 255), anchor="lm")
        ImageDraw.Draw(im).text((202 * K4, 15 * K4), "ON" if on else "OFF", font=ImageFont.truetype(FONT, 18 * K4), fill=(ON if on else (110, 110, 114)) + (255,), anchor="rm")
        frames.append(im.resize((214, 30), Image.LANCZOS))
    strip("mx_state_%s.png" % name, frames)
def mixkeys(on):
    out, x = [], 16
    for i, (text, w) in enumerate(MIXKEYS):
        name = "mx_page%d%s.png" % (i, "_on" if i == on else "")
        strip(name, [key(w, 72, text, 21, ink=ON + (255,) if i == on else INK, lit=i == on)])
        out.append({"image": name, "x": x, "y": 540, "w": w, "h": 72})
        x += w + 8
    out.append({"image": "mx_pads.png", "param": "Mix Pads", "frames": 2, "x": x, "y": 540, "w": 136, "h": 72})
    out += [{"image": "mx_state.png", "x": 1030, "y": 540, "w": 230, "h": 72}, {"image": "mx_state_comp.png", "param": "Comp", "frames": 2, "x": 1038, "y": 546, "w": 214, "h": 30},
            {"image": "mx_state_limit.png", "param": "Limiter", "frames": 2, "x": 1038, "y": 576, "w": 214, "h": 30}]
    return out
# PUNCH: 12 knobs, four and four as the Q-Links; COMP: the compressor and the limiter
def titled(name, windows, titles):
    panel(name, windows)
    im = Image.open(os.path.join(ASSETS, name))
    d = ImageDraw.Draw(im)
    for x, y, text, size, color in titles:
        d.text((x, y), text, font=ImageFont.truetype(FONT, size), fill=color + (255,), anchor="lm")
    im.save(os.path.join(ASSETS, name))
WHITE, SOFT = (236, 236, 238), (156, 156, 160)
PUNCHES = (("ATTACK", "the first hit"), ("SUSTAIN", "how it rings out"), ("BOOM", "deep tone below"), ("BOOM TUNE", "its pitch"), ("SHACK", "noise on top"), ("SHIFT", "moves all tones"), ("SPACE", "small room"), ("ROOM SIZE", "how large"),
           ("COMPRESS", "dense, even"), ("SATURATE", "warm to dirty"), ("MORE", "louder, no peaks"), ("OUTPUT", "after all this"))
titled("panel_punch.png", [(16 + 314 * (i % 4), 6 + 174 * (i // 4), 306, 168) for i in range(12)],
       [t for i, (a, b) in enumerate(PUNCHES) for t in ((34 + 314 * (i % 4), 28 + 174 * (i // 4), a, 22, ON), (34 + 314 * (i % 4), 154 + 174 * (i // 4), b, 18, SOFT))])
COMPS = ("THRESHOLD", "RATIO", "ATTACK", "RELEASE", "MAKE-UP", "MIX", "SIDECHAIN", "FREQUENCY")
titled("panel_comp.png", [(16, 6, 924, 516), (948, 6, 316, 516)],
       [(36, 34, "COMPRESSOR", 27, ON), (968, 34, "LIMITER", 27, ON), (36, 96, "WORKS BY", 18, SOFT), (968, 96, "WORKS BY", 18, SOFT), (968, 146, "GAIN", 20, WHITE), (968, 306, "CEILING", 20, WHITE)]
       + [(36 + 226 * (i % 4), 146 + 160 * (i // 4), a, 20, WHITE) for i, a in enumerate(COMPS)]
       + [(36, 464, "SIDECHAIN: the mix itself or one track pushes the others down, as a kick does.", 19, SOFT), (36, 492, "FREQUENCY: it listens only there. COMP on a channel: off = this track stays as it is.", 19, SOFT),
          (968, 464, "The last thing before the", 19, SOFT), (968, 492, "output. Nothing gets louder.", 19, SOFT)])
strip("mx_on.png", [key(110, 50, "OFF", 23), key(110, 50, "ON", 23, cap=LIT, ink=(255, 255, 255, 255), frame=(84, 232, 172))])
def cuts(w):
    out = []
    for n in range(25):
        im = Image.new("RGBA", (w, 18), CLEAR)
        d = ImageDraw.Draw(im)
        step = w / 24
        for k in range(24):
            d.rectangle((int(k * step), 1, int((k + 1) * step) - 3, 16), fill=(AMBER if k < n else (38, 32, 22)) + (255,))
        out.append(im)
    return out
strip("mx_cut.png", cuts(790))
strip("mx_cut2.png", cuts(170))
comps = [{"image": "mx_on.png", "param": "Comp", "frames": 2, "x": 814, "y": 14, "w": 110, "h": 50}, {"image": "mx_on.png", "param": "Limiter", "frames": 2, "x": 1138, "y": 14, "w": 110, "h": 50},
         {"image": "mx_cut.png", "param": "Comp Meter", "frames": 25, "x": 134, "y": 87, "w": 790, "h": 18}, {"image": "mx_cut2.png", "param": "Limiter Meter", "frames": 25, "x": 1078, "y": 87, "w": 170, "h": 18}]


def knobs(*names):
    return ["empty" if n is None else {"param": n, "widget": w} for n, w in names]


K, W, NONE = "knob", "switch", (None, None)
for art, x, y, name, w, h in ((sounds, 893, 552, "torecord", 179, 60), (sounds, 1082, 552, "togroups", 179, 60), (groups, 23, 556, "tosounds", 302, 60), (groups, 333, 556, "torecord2", 302, 60)):
    button(name + ".png", w, h, {"torec": "RECORD", "togro": "M GROUPS", "tosou": "SOUNDS"}[name[:5]], 24)
    art.append({"image": name + ".png", "x": x, "y": y, "w": w, "h": h})
ui = {"kit": {"accent": "ff3fcf98"}, "qlinkGroups": "rows", "pages": [
    {"name": "TRACKS", "background": "panel_tracks.png", "controls": [], "art": tracks},
    {"name": "LIVE", "background": "panel_live.png", "controls": [], "art": live},
    {"name": "SONG", "background": "panel_song.png", "controls": [], "art": song},
    # Two layers of 16 Q-Links, each with the parameter that the user put there; make_skin.py adds the knobs
    {"name": "Q-LINKS", "background": "panel.png", "controls": [], "art": four_keys(0)},
    {"name": "Q-LINKS 2", "background": "panel.png", "controls": [], "art": four_keys(1)},
    {"name": "LAYOUT", "background": "panel_layout.png", "controls": [], "art": layout},
    {"name": "SOUNDS", "background": "panel_sounds.png", "controls": [], "art": sounds},
    {"name": "RECORD", "background": "panel_record.png", "controls": knobs(("Input", W), ("Starts", W)), "art": records},
    {"name": "BEATS", "background": "panel_beats.png", "controls": [], "art": beats},
    {"name": "RENAME", "background": "panel_name.png", "controls": [], "art": pattern_names},
    {"name": "NAME", "background": "panel_name.png", "controls": [], "art": names},
    {"name": "M GROUPS", "background": "panel_groups.png", "controls": [], "art": groups},
    # one knob, so that the SDK makes this kind; make_skin.py takes it away and adds its own
    {"name": "LFO", "background": "panel_lfo.png", "controls": knobs(("Depth", K)), "art": lfos},
    {"name": "AUTO", "background": "panel_auto.png", "controls": [], "art": autos},
    {"name": "ADD", "background": "panel_add.png", "controls": [], "art": adds},
    # make_skin.py moves these controls into the four fields of the page
    {"name": "SETUP", "background": "panel_setup.png", "controls": knobs(("Master", K), ("Restart", K), ("Count-In", W), NONE, NONE, ("Pad Lights", W), NONE, ("MIDI Out", W)),
     "art": [*({"image": name + ".png", "param": param, "frames": 2, "x": x, "y": y, "w": 112, "h": 64} for name, param, x, y in
               (("learn", "Learn Pads", 1139, 110), ("padsound", "Pad Sound", 299, 376), ("tracksound", "Track Sound", 299, 446), ("midionly", "MIDI Only", 719, 376), ("classic", "Classic Pads", 719, 446))),
             *({"image": "accent%d.png" % (i + 1), "param": "Accent", "frames": len(PALETTE), "x": 875 + 94 * i, "y": 376, "w": 88, "h": 60} for i in range(len(PALETTE))),
             {"image": "reset.png", "param": "Sure", "frames": 5, "x": 875, "y": 446, "w": 370, "h": 60}]},
    {"name": "GROOVE", "background": "panel_groove.png", "controls": [], "art": grooves},
    {"name": "MIXER", "background": "panel_mixer.png", "controls": [], "art": channels + mixkeys(0)},
    {"name": "MIXER 2", "background": "panel_mixer.png", "controls": [], "art": channels + mixkeys(1)},
    {"name": "PUNCH", "background": "panel_punch.png", "controls": [], "art": mixkeys(2)},
    {"name": "COMP", "background": "panel_comp.png", "controls": [], "art": comps + mixkeys(3)},
]}
if ACCENT == 0:
    json.dump(ui, open(os.path.join(HERE, "ui.json"), "w"), indent=1)
    # The same pictures in the other accents: only those that look different stay, as name@1.png and so on. make_skin.py puts them on the pages.
    with tempfile.TemporaryDirectory() as tmp:
        runs = []
        for n in range(1, len(PALETTE)):
            os.mkdir(os.path.join(tmp, str(n)))
            runs.append(subprocess.Popen([sys.executable, os.path.abspath(__file__), sys.argv[1]], env=dict(os.environ, STEG_ACCENT=str(n), STEG_ASSETS=os.path.join(tmp, str(n)))))
        assert all(run.wait() == 0 for run in runs)
        for name in os.listdir(ASSETS):
            if "@" in name:
                os.remove(os.path.join(ASSETS, name))
        for name in sorted(os.listdir(os.path.join(tmp, "1"))):
            pictures = [Image.open(os.path.join(folder, name)).convert("RGBA") for folder in (ASSETS, *(os.path.join(tmp, str(n)) for n in range(1, len(PALETTE))))]
            if any(p.tobytes() != pictures[0].tobytes() for p in pictures):
                for n, p in enumerate(pictures[1:], 1):
                    p.save(os.path.join(ASSETS, name[:-4] + "@%d.png" % n))

"""Draws the pictures in assets/ and writes ui.json for the pages of Steg. Needs Pillow.

Usage, from anywhere: python3 make_ui.py <SDK folder>/tools/fonts
Then: delete skins/, run the SDK's build.py, run make_skin.py, run build.py again.
"""
import json, os, sys
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ASSETS = os.path.join(HERE, "assets")
FONT = os.path.join(sys.argv[1], "TitilliumWeb-SemiBold.ttf")
CLEAR = (0, 0, 0, 0)
os.makedirs(ASSETS, exist_ok=True)


K4 = 4   # everything is drawn at 4x and scaled down
CAP, INK = (33, 33, 36), (196, 196, 198, 255)                  # the keys and their printed letters
OFF, DIM, ON, AMBER = (50, 52, 51), (34, 130, 96), (84, 232, 172), (255, 176, 48)   # AMBER only for what moves or waits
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


# TRACKS: the 16 drums in one list (a light = has steps, bright = chosen) ...
tracks = []
panel("panel_tracks.png", [(8, 3, 442, 617), (466, 4, 798, 40), (890, 266, 304, 44), (736, 540, 128, 66), (874, 316, 112, 44), (1098, 316, 112, 44)])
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
logo.resize((342, round(342 * logo.height / logo.width)), Image.LANCZOS).save(os.path.join(ASSETS, "logo.png"))
tracks.append({"image": "logo.png", "x": 871, "y": 52, "w": 342, "h": round(342 * logo.height / logo.width)})


def heartbeat(n, frames, w=444, h=112):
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
tracks.append({"image": "beat.png", "param": "Beat", "frames": BEATS, "x": 820, "y": 147, "w": 444, "h": 112})


# in its corner, a green SONG while the song plays, in the dots of an old LCD: 5 dots high, unlit dots shine through
rows = [".. .### .##. #...# .###", "## #... #..# ##..# #...", "## .##. #..# #.#.# #.##", ".. ...# #..# #..## #..#", ".. ###. .##. #...# .###"]
im = Image.new("RGBA", (80, 23), CLEAR)
lit = Image.new("L", im.size, 0)
for r, line in enumerate(rows):
    for c, dot in enumerate(line):
        box = (5 + 3 * c, 4 + 3 * r, 6 + 3 * c, 5 + 3 * r)   # 2 x 2 pixels and one between them: sharp on the screen, nothing smoothed
        if dot == "#":
            ImageDraw.Draw(lit).rectangle(box, fill=255)
        elif c > 2 and dot == ".":
            ImageDraw.Draw(im).rectangle(box, fill=(90, 255, 180, 30))
glow = Image.new("RGBA", im.size, (40, 230, 140, 255))
glow.putalpha(lit.filter(ImageFilter.GaussianBlur(2)).point(lambda v: v // 2))
im = Image.alpha_composite(im, glow)
im.paste((112, 255, 190, 255), (0, 0), lit)
dim = im.copy()   # it blinks with the beat: bright, dim
dim.putalpha(im.getchannel("A").point(lambda v: v * 3 // 10))
strip("songlight.png", [Image.new("RGBA", im.size, CLEAR), dim, im])
tracks.append({"image": "songlight.png", "param": "Song Light", "frames": 3, "x": 1165, "y": 161, "w": 80, "h": 23})
# ... and the bars of the chosen drum: behind its end, inside without steps, with steps, playing, shown
strip("bar.png", [key(80, 72, cap=(27, 27, 29)), key(80, 72, light=DIM, cap=(22, 52, 42)), key(80, 72, light=ON, glow=True, cap=(24, 82, 62)),
                  key(80, 72, light=AMBER, glow=True, cap=(150, 92, 14)), key(80, 72, light=(255, 246, 220), glow=True, cap=LIT)])
for i in range(16):
    tracks.append({"image": "bar.png", "param": "Bar State %d" % (i + 1), "frames": 5, "x": 466 + 86 * (i % 4), "y": 54 + 78 * (i // 4), "w": 80, "h": 72})
button("prev.png", 64, 44, "<", 28)
button("next.png", 64, 44, ">", 28)
button("less.png", 50, 44, "-", 30)
button("more.png", 50, 44, "+", 28)
KEYTEXT = 17.75   # all keys of the page TRACKS: as big as the numbers of the bars
button("paste.png", 128, 72, "PASTE\nBAR", KEYTEXT)
button("copy.png", 128, 72, "COPY\nBAR", KEYTEXT)
strip("stepcopy.png", [key(259, 72, "STEP COPY", KEYTEXT), key(259, 72, "STEP COPY", KEYTEXT, ink=ON + (255,), lit=True)])
tracks.append({"image": "stepcopy.png", "param": "Step Copy", "frames": 2, "x": 1004, "y": 454, "w": 259, "h": 72})
for name, text in (("follow", "FOLLOW"), ("fullvel", "FULL VEL")):
    strip(name + ".png", [key(128, 72, text, KEYTEXT), key(128, 72, text, KEYTEXT, ink=ON + (255,), lit=True)])
def area(w=814, h=84):
    """A fine line around the keys that the switch ALL / TRACK works on, and a slightly darker ground."""
    k = K4
    im = Image.new("RGBA", (w * k, h * k), CLEAR)
    outer = rounded(im.size, (0, 0, w * k - 1, h * k - 1), 15 * k)
    im.paste((0, 0, 0, 70), (0, 0), outer)
    line = ImageChops.subtract(outer, rounded(im.size, (3 * k // 2, 3 * k // 2, w * k - 1 - 3 * k // 2, h * k - 1 - 3 * k // 2), 27 * k // 2))
    im.paste((104, 150, 131, 255), (0, 0), line)
    return im.resize((w, h), Image.LANCZOS)


def toggle(right, w=259, h=72):
    """A small lever of metal in a slot of the housing. What it turns on is hidden below. It leans to the word that is on."""
    k = K4
    W, H = w * k, h * k
    im = Image.new("RGBA", (W, H), CLEAR)
    im.paste((74, 75, 80, 255), (0, 0), rounded((W, H), (0, k, W - 1, H - 1), 12 * k))                      # the housing
    im.paste((8, 8, 9, 255), (0, 0), rounded((W, H), (0, 0, W - 1, H - 2 * k), 12 * k))
    im.paste(shade((W, H), (46, 47, 51), (31, 32, 35)), (0, 0), rounded((W, H), (3 * k, 3 * k, W - 3 * k - 1, H - 5 * k), 10 * k))
    cx, cy = 121 * k, H // 2 - k
    pill = lambda x, y, grow=0: rounded((W, H), (cx - (x + grow) * k, cy - (y + grow) * k, cx + (x + grow) * k, cy + (y + grow) * k), (y + grow) * k)
    # the slot: a bevel that catches the light below, a dark one above, and the depth
    bevel = Image.new("RGBA", (W, H), (16, 16, 18, 255))
    bevel.paste(shade((W, 30 * k), (14, 14, 16), (112, 115, 121)), (0, cy - 15 * k))
    im.paste(bevel, (0, 0), pill(41, 13, 2))
    hole = Image.new("RGBA", (W, H), (22, 22, 24, 255))
    hole.paste(shade((W, 26 * k), (1, 1, 2), (25, 26, 28)), (0, cy - 13 * k))
    im.paste(hole, (0, 0), pill(41, 13))
    way = 1 if right else -1
    base, tip = cx + way * 4 * k, cx + way * 29 * k
    lever = Image.new("L", (W, H), 0)
    d = ImageDraw.Draw(lever)
    d.polygon(((base, cy - 5 * k), (tip, cy - 9 * k), (tip, cy + 9 * k), (base, cy + 5 * k)), fill=255)
    d.ellipse((base - 5 * k, cy - 5 * k, base + 5 * k, cy + 5 * k), fill=255)
    d.ellipse((tip - 10 * k, cy - 10 * k, tip + 10 * k, cy + 10 * k), fill=255)
    shadow = ImageChops.offset(lever, 0, 4 * k).filter(ImageFilter.GaussianBlur(3 * k))
    im.paste((0, 0, 0, 255), (0, 0), ImageChops.multiply(shadow, rounded((W, H), (3 * k, 3 * k, W - 3 * k - 1, H - 5 * k), 10 * k)).point(lambda v: v * 4 // 5))
    metal = Image.new("RGBA", (W, H), (96, 99, 105, 255))                                                    # round: light from above
    metal.paste(shade((W, 8 * k), (196, 199, 204), (250, 251, 253)), (0, cy - 10 * k))
    metal.paste(shade((W, 12 * k), (250, 251, 253), (92, 95, 101)), (0, cy - 2 * k))
    deep = Image.new("L", (W, H), 0)                                                                         # it comes up out of the dark
    for n in range(26 * k):
        ImageDraw.Draw(deep).line((base - way * 6 * k + way * n, 0, base - way * 6 * k + way * n, H), fill=225 - 225 * n // (26 * k))
    metal.paste((8, 8, 9, 255), (0, 0), deep)
    im.paste(metal, (0, 0), lever)
    shine = Image.new("L", (W, H), 0)
    ImageDraw.Draw(shine).ellipse((tip - 6 * k, cy - 7 * k, tip + 5 * k, cy - 1 * k), fill=200)
    im.paste((255, 255, 255, 255), (0, 0), shine.filter(ImageFilter.GaussianBlur(3 * k // 2)))
    for i, (text, x) in enumerate((("ALL", 40), ("TRACK", 212))):
        letters = Image.new("L", (W, H), 0)
        ImageDraw.Draw(letters).text((x * k, h * k // 2 - k), text, font=ImageFont.truetype(FONT, 22 * k), fill=255, anchor="mm")
        on = i == int(right)
        if on:
            im.paste(ON + (255,), (0, 0), letters.filter(ImageFilter.GaussianBlur(5 * k)))
        im.paste((ON if on else (125, 125, 128)) + (255,), (0, 0), letters)
    return im.resize((w, h), Image.LANCZOS)


area().save(os.path.join(ASSETS, "area.png"))
tracks.append({"image": "area.png", "x": 458, "y": 366, "w": 814, "h": 84})
halves = [toggle(False), toggle(True)]   # ALL | TRACK
strip("alltrack.png", halves)
button("clear.png", 128, 72, "CLEAR\nBAR", KEYTEXT)
button("clearlocks.png", 128, 72, "CLEAR\nLOCKS", KEYTEXT)
tracks.append({"image": "clearlocks.png", "x": 866, "y": 372, "w": 128, "h": 72})
# The key for the two layers of Q-Links: make_skin.py puts the second picture on the second layer
button("qlinks1.png", 128, 72, "Q-LINKS\n1 - 16", KEYTEXT)
strip("qlinks2.png", [key(128, 72, "Q-LINKS\n17 - 32", KEYTEXT, ink=ON + (255,), lit=True)])
tracks.append({"image": "qlinks1.png", "x": 866, "y": 536, "w": 128, "h": 72})
for name, text in (("keys1", "1 - 16"), ("keys2", "17 - 32"), ("keys3", "LAYOUT"), ("done", "DONE")):   # and at the top of the page Q-LINKS
    button(name + ".png", 150, 54, text, 24)
    strip(name + "_on.png", [key(150, 54, text, 24, ink=ON + (255,), lit=True)])
button("double.png", 128, 72, "DOUBLE", KEYTEXT)
RED, YELLOW = (255, 84, 70), (255, 214, 64)   # muted, soloed
mixes = []
for state in range(3):   # MUTE | SOLO of the chosen drum
    im = Image.new("RGBA", (259, 72), CLEAR)
    for i, (text, c) in enumerate((("MUTE", RED), ("SOLO", YELLOW))):
        im.alpha_composite(key(128, 72, text, KEYTEXT, ink=c + (255,) if state == i + 1 else INK, lit=state == i + 1), (131 * i, 0))
    mixes.append(im)
strip("mix.png", mixes)
strip("length.png", [key(128, 72, "LENGTH", KEYTEXT), key(128, 72, "LENGTH", KEYTEXT, cap=(206, 124, 16), ink=(255, 255, 255, 255))])
for name, text in (("midionly", "MIDI ONLY"), ("classic", "CLASSIC PADS"), ("learn", "LEARN PADS"), ("padsound", "PAD SOUND")):
    strip(name + ".png", [key(246, 54, text, 24), key(246, 54, text, 24, ink=ON + (255,), lit=True)])
RED_CAP, GREEN = dict(cap=(176, 34, 34), ink=(255, 255, 255, 255)), dict(cap=LIT, ink=(255, 255, 255, 255), frame=(84, 232, 172))
button("create.png", 259, 72, "CREATE PATTERN", KEYTEXT, **GREEN)   # this one and ADD TO SONG build the song
tracks += [{"image": "prev.png", "x": 820, "y": 266, "w": 64, "h": 44}, {"image": "next.png", "x": 1200, "y": 266, "w": 64, "h": 44}]
for x, name in ((820, "less"), (990, "more"), (1044, "less"), (1214, "more")):   # speed and swing of the chosen drum
    tracks.append({"image": name + ".png", "x": x, "y": 316, "w": 50, "h": 44})
for name, i in (("copy", 0), ("paste", 1), ("alltrack", 2), ("mix", 3), ("follow", 4)):
    e = {"image": name + ".png", "x": 466 + 269 * (i % 3), "y": 372 + 82 * (i // 3), "w": 259, "h": 72}
    if i in (0, 1):
        e["w"] = 128
    if i == 1:
        e["x"] = 597   # beside COPY
    if i == 3:
        e.update(param="Mix", frames=3)
    if i in (2, 4):
        e.update(param="Follow" if i == 4 else "Own Length", frames=2)
    if i == 4:
        e["w"] = 128
        tracks.append({"image": "fullvel.png", "param": "Full Velocity", "frames": 2, "x": 866, "y": 454, "w": 128, "h": 72})
    tracks.append(e)
tracks.append({"image": "length.png", "param": "Set Length", "frames": 2, "x": 466, "y": 536, "w": 128, "h": 72})
tracks.append({"image": "double.png", "x": 597, "y": 536, "w": 128, "h": 72})
tracks += [{"image": "clear.png", "x": 735, "y": 372, "w": 128, "h": 72}, {"image": "create.png", "x": 1004, "y": 536, "w": 259, "h": 72}]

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


def green(name, w, h, text, tx=None):   # the buttons of the sound browser
    im = key(w, h, text, ink=ON + (255,), frame=(34, 130, 96), tx=tx)
    strip(name, [arrow(im, "back", 82, h // 2 - 1, ON + (255,)) if name == "up.png" else im])


green("up.png", 368, 60, "FOLDER UP", 200)
green("pageup.png", 179, 60, "PAGE -")
green("pagedown.png", 179, 60, "PAGE +")
strip("load.png", [arrow(key(368, 84, "LOAD", 34, cap=LIT, ink=(255, 255, 255, 255), frame=(84, 232, 172), tx=200), "load", 118, 41, (255, 255, 255, 255))])
green("prev2.png", 179, 60, "TRACK -")
green("next2.png", 179, 60, "TRACK +")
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
RED_INK = (255, 84, 70, 255)
strip("rec.png", [key(192, 84, "REC", 32, ink=RED_INK, frame=(150, 44, 40)), key(192, 84, "WAITING", 28, cap=(150, 92, 14), ink=(255, 255, 255, 255)),
                  key(192, 84, "STOP", 32, **RED_CAP), key(192, 84, "STOP NOW", 28, **RED_CAP), key(192, 84, "SAVING", 28)])
strip("recplay.png", [key(192, 84, "PLAY", 32, ink=ON + (255,), frame=(34, 130, 96)), key(192, 84, "STOP", 32, cap=LIT, ink=(255, 255, 255, 255), frame=(84, 232, 172))])
strip("recundo.png", [key(192, 84, "UNDO", 30, ink=(84, 84, 86, 255)), key(192, 84, "UNDO", 30), key(192, 84, "REDO", 30)])
strip("recmonitor.png", [key(204, 60, "MONITOR", 26), key(204, 60, "MONITOR", 26, ink=ON + (255,), lit=True)])
button("recname.png", 192, 84, "NAME", 30)
records += [{"image": "recmonitor.png", "param": "Monitor State", "frames": 2, "x": 1046, "y": 545, "w": 204, "h": 60}, {"image": "recname.png", "x": 1072, "y": 288, "w": 192, "h": 84}]
for x, name, param, n in ((466, "rec", "Record State", 5), (668, "recplay", "Record Plays", 2), (870, "recundo", "Undo State", 3)):
    records.append({"image": name + ".png", "param": param, "frames": n, "x": x, "y": 288, "w": 192, "h": 84})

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
panel("panel_song.png", [(15, 48, 388, 346), (416, 48, 848, 346), (572, 404, 96, 72), (800, 404, 96, 72)])
song = []
def sorted_box(a, b, c, d):
    return min(a, c), min(b, d), max(a, c), max(b, d)
def place(image, x, y, w, h, **more):
    song.append(dict({"image": image, "x": x, "y": y, "w": w, "h": h}, **more))
for name, text in (("back", "<"), ("on", ">")):
    button("list_%s.png" % name, 76, 42, text, 26)
for x in (242, 1103):
    place("list_back.png", x, 2, 76, 42); place("list_on.png", x + 82, 2, 76, 42)
playing = (150, 92, 14)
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
button("patrename.png", 125, 68, "RENAME", 22)
button("beats.png", 256, 68, "BEATS", 27, **GREEN)
place("beats.png", 146, 556, 256, 68)
place("patrename.png", 15, 556, 125, 68)
button("add.png", 388, 72, "ADD TO SONG", 27, **GREEN)
place("add.png", 15, 404, 388, 72)
for i, name in enumerate(("EDIT", "UPDATE", "DELETE")):   # the frames of Ask: nothing, edit, update, delete, standard, factory
    strip("pat_%s.png" % name.lower(), [key(125, 68, "SURE?", 23, **RED_CAP) if k == i + 1 else key(125, 68, name, 23) for k in range(6)])
    place("pat_%s.png" % name.lower(), 15 + 131 * i, 484, 125, 68, param="Ask", frames=6)
strip("songon.png", [key(92, 72, "SONG", 24), key(92, 72, "SONG", 24, ink=ON + (255,), lit=True)])
place("songon.png", 416, 404, 92, 72, param="Song", frames=2)
for name, text, x, w, size in (("less", "-", 512, 58, 34), ("more", "+", 670, 58, 34), ("up", "UP", 962, 88, 22), ("down", "DOWN", 1054, 92, 22), ("remove", "REMOVE", 1150, 114, 22)):
    button("part_%s.png" % name, w, 72, text, size)
    place("part_%s.png" % name, x, 404, w, 72)
place("part_less.png", 740, 404, 58, 72); place("part_more.png", 898, 404, 58, 72)   # its swing
for i in range(16):
    n = dict(tx=20 if i < 9 else 24, ty=21)
    strip("mute%d.png" % (i + 1), [key(102, 68, cap=(27, 27, 29)), key(102, 68, str(i + 1), 23, light=ON, at=(84, 20), glow=True, **n), key(102, 68, str(i + 1), 23, light=(255, 62, 48), at=(84, 20), glow=True, **n),
                                       key(102, 68, str(i + 1), 23, light=(255, 210, 50), at=(84, 20), glow=True, **n), key(102, 68, str(i + 1), 23, ink=(96, 96, 99, 255), light=(44, 46, 48), at=(84, 20), **n)])
    place("mute%d.png" % (i + 1), 416 + int(106.6 * (i % 8)), 484 + 72 * (i // 8), 102, 68, param="Mute State %d" % (i + 1), frames=5)


# LAYOUT: the 16 places of a layer on top, below them all parameters (in groups, not in the order of their numbers)
panel("panel_layout.png", [])
PICKS = ["Volume", "Pan", "Velocity", "Tune", "Attack", "Decay", "Start", "End", "Reverse", "Cutoff", "Reso", "Filter Type", "Filter Env", "Env Decay",
         "Drive", "Bits", "Sample Rate", "Send 1", "Send 2", "Send 3", "Bar", "Length", "Ratchets", "Ramp", "Micro Timing", "Probability", "Condition", "Drum Speed", "Swing", "Stretch", "FREE"]
NUMBERS = ["FREE", "Bar", "Tune", "Attack", "Decay", "Velocity", "Send 1", "Send 2", "Send 3", "Length", "Ratchets", "Ramp", "Start", "Volume", "Pan", "Cutoff", "Reso",
           "Probability", "Condition", "Filter Type", "Filter Env", "Env Decay", "Drive", "Bits", "Sample Rate", "End", "Reverse", "Micro Timing", "Drum Speed", "Swing", "Stretch"]   # as in target() in Steg.cpp


def keys(*images):
    return [{"image": name, "x": 797 + 156 * i, "y": 6, "w": 150, "h": 54} for i, name in enumerate(images)]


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
    strip(name + ".png", [key(410, 62, "SURE?", 24, **RED_CAP) if k == i + 4 else key(410, 62, text, 24) for k in range(6)])
    layout.append({"image": name + ".png", "param": "Ask", "frames": 6, "x": 435 + 418 * i, "y": 558, "w": 410, "h": 62})

# SETUP: four fields, each with its controls on top and what they do below
panel("panel_setup.png", [(x, y, 618, 300) for y in (8, 318) for x in (15, 647)])
im = Image.open(os.path.join(ASSETS, "panel_setup.png"))
for y in (8, 318):
    for x in (15, 647):
        for at in (48, 172):
            im.paste((52, 54, 57, 255), (x + 20, y + at, x + 598, y + at + 1))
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
button("mod_setup.png", 146, 58, "SETUP", 24)
strip("mod_add.png", [key(270, 58, "ADD CONNECTION", 24, ink=ON + (255,), frame=(34, 130, 96))])
button("mod_remove.png", 170, 58, "REMOVE", 24)
button("mod_back.png", 160, 58, "<", 28)
button("mod_on.png", 160, 58, ">", 28)
for name, x, w in (("add", 335, 270), ("remove", 610, 170), ("back", 785, 160), ("on", 950, 160), ("setup", 1119, 146)):
    lfos.append({"image": "mod_%s.png" % name, "x": x, "y": 410, "w": w, "h": 58})


# BEATS: the styles, the beats of the chosen style, and what to do with one
panel("panel_beats.png", [(15, 48, 322, 574), (349, 48, 522, 574), (884, 4, 380, 44), (884, 52, 380, 38)])
beats = []
strip("btstyle_row.png", [key(310, 54, cap=(27, 27, 29)), key(310, 54), key(310, 54, cap=LIT), key(310, 54, cap=LIT)])
strip("bt_row.png", [key(510, 54, cap=(27, 27, 29)), key(510, 54), key(510, 54, cap=LIT), key(510, 54, cap=(150, 92, 14))])   # none, there, chosen, playing
for i in range(10):
    beats += [{"image": "btstyle_row.png", "param": "Style State %d" % (i + 1), "frames": 4, "x": 21, "y": 52 + 57 * i, "w": 310, "h": 54},
              {"image": "bt_row.png", "param": "Beat State %d" % (i + 1), "frames": 4, "x": 355, "y": 52 + 57 * i, "w": 510, "h": 54}]
button("bt_back.png", 76, 42, "<", 26)
button("bt_on.png", 76, 42, ">", 26)
beats += [{"image": "bt_%s.png" % n, "x": x, "y": 3, "w": 76, "h": 42} for n, x in (("back", 179), ("on", 259), ("back", 713), ("on", 793))]
strip("bt_play.png", [key(380, 76, "PLAY", 30, ink=ON + (255,), frame=(34, 130, 96)), key(380, 76, "STOP", 30, cap=(150, 92, 14), ink=(255, 255, 255, 255))])
loads = [arrow(key(380, 84, text, 32, tx=212, **more), "load", 96 if k else 70, 41, (255, 255, 255, 255)) for k, (text, more) in enumerate((("LOAD ON TRACKS", GREEN), ("SURE?", RED_CAP), ("LOAD ON TRACKS", GREEN)))]
strip("bt_load.png", loads)
button("bt_new.png", 380, 66, "CREATE PATTERN", 26, **GREEN)
button("bt_save.png", 380, 66, "SAVE TRACKS AS BEAT", 26)
button("bt_rename.png", 186, 60, "RENAME", 24)
strip("bt_delete.png", [key(186, 60, "SURE?", 24, **RED_CAP) if k == 2 else key(186, 60, "DELETE", 24) for k in range(3)])
beats += [{"image": "bt_play.png", "param": "Beat Plays", "frames": 2, "x": 884, "y": 98, "w": 380, "h": 76}, {"image": "bt_load.png", "param": "Beat Ask", "frames": 3, "x": 884, "y": 182, "w": 380, "h": 84},
          {"image": "bt_new.png", "x": 884, "y": 274, "w": 380, "h": 66}, {"image": "bt_save.png", "x": 884, "y": 386, "w": 380, "h": 66},
          {"image": "bt_rename.png", "x": 884, "y": 460, "w": 186, "h": 60}, {"image": "bt_delete.png", "param": "Beat Ask", "frames": 3, "x": 1078, "y": 460, "w": 186, "h": 60}]

# GROOVE: the 16 drums with how much of the groove each gets, the list of grooves, and the 16 steps of the chosen one
STEP_X = [469 + int(49.6 * i) for i in range(16)]   # the same in make_skin.py
panel("panel_groove.png", [(8, 3, 442, 617), (466, 4, 398, 262), (874, 116, 390, 40), (466, 302, 798, 146), (466, 482, 798, 110)])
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
strip("gr_row.png", [key(386, 38, cap=(27, 27, 29)), key(386, 38), key(386, 38, cap=LIT), key(386, 38, cap=LIT)])
grooves += [{"image": "gr_row.png", "param": "Groove State %d" % (i + 1), "frames": 4, "x": 472, "y": 54 + 42 * i, "w": 386, "h": 38} for i in range(5)]
button("gr_back.png", 64, 40, "<", 26)
button("gr_on.png", 64, 40, ">", 26)
button("gr_save.png", 92, 50, "SAVE", 22, **GREEN)
strip("gr_delete.png", [key(92, 50, "DELETE", 21), key(92, 50, "SURE?", 21, **RED_CAP)])
button("gr_rename.png", 192, 48, "RENAME", 22)
grooves += [{"image": "gr_back.png", "x": 728, "y": 9, "w": 64, "h": 40}, {"image": "gr_on.png", "x": 794, "y": 9, "w": 64, "h": 40}, {"image": "gr_save.png", "x": 1072, "y": 4, "w": 92, "h": 50},
            {"image": "gr_delete.png", "param": "Groove Ask", "frames": 2, "x": 1172, "y": 4, "w": 92, "h": 50}, {"image": "gr_rename.png", "x": 1072, "y": 60, "w": 192, "h": 48}]
turns = []   # three layers of Q-Links: which of them is lit
for i, text in enumerate(("DEPTH", "VELOCITY", "TIMING")):
    button("gr_turn%d.png" % i, 126, 66, text, 22)
    strip("gr_turn%d_on.png" % i, [key(126, 66, text, 22, ink=ON + (255,), lit=True)])
    turns.append(lambda on, i=i: {"image": "gr_turn%d%s.png" % (i, "_on" if on == i else ""), "x": 874 + 132 * i, "y": 200, "w": 126, "h": 66})
grooves = [grooves + [t(on) for t in turns] for on in range(3)]


def knobs(*names):
    return ["empty" if n is None else {"param": n, "widget": w} for n, w in names]


K, W, NONE = "knob", "switch", (None, None)
ui = {"kit": {"accent": "ff3fcf98"}, "qlinkGroups": "rows", "pages": [
    {"name": "TRACKS", "background": "panel_tracks.png", "controls": [], "art": tracks},
    {"name": "SONG", "background": "panel_song.png", "controls": [], "art": song},
    # Two layers of 16 Q-Links, each with the parameter that the user put there; make_skin.py adds the knobs
    {"name": "Q-LINKS", "background": "panel.png", "controls": [], "art": keys("keys1_on.png", "keys2.png", "keys3.png")},
    {"name": "Q-LINKS 2", "background": "panel.png", "controls": [], "art": keys("keys1.png", "keys2_on.png", "keys3.png")},
    {"name": "LAYOUT", "background": "panel_layout.png", "controls": [], "art": layout},
    {"name": "SOUNDS", "background": "panel_sounds.png", "controls": [], "art": sounds},
    {"name": "RECORD", "background": "panel_record.png", "controls": knobs(("Input", W), ("Starts", W)), "art": records},
    {"name": "BEATS", "background": "panel_beats.png", "controls": [], "art": beats},
    {"name": "RENAME", "background": "panel_name.png", "controls": [], "art": pattern_names},
    {"name": "BT NAME", "background": "panel_name.png", "controls": [], "art": pattern_names},
    {"name": "NAME", "background": "panel_name.png", "controls": [], "art": names},
    {"name": "M GROUPS", "background": "panel_groups.png", "controls": [], "art": groups},
    # one knob, so that the SDK makes this kind; make_skin.py takes it away and adds its own
    {"name": "LFO", "background": "panel_lfo.png", "controls": knobs(("Depth", K)), "art": lfos},
    # make_skin.py moves these controls into the four fields of the page
    {"name": "SETUP", "background": "panel_setup.png", "controls": knobs(("Master", K), ("Restart", K), ("Count-In", W), NONE, NONE, ("Pad Lights", W), NONE, ("MIDI Out", W)),
     "art": [{"image": "midionly.png", "param": "MIDI Only", "frames": 2, "x": 974, "y": 372, "w": 246, "h": 54}, {"image": "classic.png", "param": "Classic Pads", "frames": 2, "x": 974, "y": 430, "w": 246, "h": 54},
             {"image": "padsound.png", "param": "Pad Sound", "frames": 2, "x": 362, "y": 415, "w": 246, "h": 54}, {"image": "learn.png", "param": "Learn Pads", "frames": 2, "x": 667, "y": 91, "w": 246, "h": 54}]},
    {"name": "GROOVE", "background": "panel_groove.png", "controls": [], "art": grooves[0]},
    {"name": "GROOVE 2", "background": "panel_groove.png", "controls": [], "art": grooves[1]},
    {"name": "GROOVE 3", "background": "panel_groove.png", "controls": [], "art": grooves[2]},
    {"name": "GR NAME", "background": "panel_name.png", "controls": [], "art": pattern_names},
]}
json.dump(ui, open(os.path.join(HERE, "ui.json"), "w"), indent=1)

"""Adds the live texts, the touch areas and the Q-Links to the generated screen pages.

Usage, after changing ui.json: delete skins/, run the SDK's build.py, run this script, run build.py again.
"""
import json, os, re, shutil
from PIL import Image, ImageChops, ImageDraw, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, "build", "yourmind music - VST - Steg", "Plugin Skins")
OUT = os.path.join(HERE, "skins")
GREY = "ff7fd0a8"   # the printed captions: soft green
ACCENT_TEXT = ("ffff6ab2", "ffff9632", "ff68a4ff", "ffbec2cc")   # words in the accent colour, as PALETTE in make_ui.py
GLASS = "ffc4ffe4"  # the names in the lists that are displays

# Parameter numbers, read from the enum in the source so they can't drift apart.
code = open(os.path.join(HERE, "src", "Steg.cpp"), encoding="utf-8").read()
P, consts, n = {}, {"kSteps": 16, "kTracks": 16, "kGroup": 16, "kGroups": 8, "kShownBars": 8, "SendBus::kSends": 3, "kAccents": 4, "kPatterns": 32, "kParts": 64, "kSongRows": 6, "kSlots": 32, "kPlaces": 16, "kTargets": 31, "kFirstTargets": 28, "kLfos": 8, "kMods": 32, "kModRows": 5, "kBtRows": 10, "kGrRows": 5, "kBeatFrames": 20, "kColumns": 96, "kNameKeys": 45, "kAuRows": 5, "kAuCols": 144, "kAuBits": 18, "kAuBlocks": 9, "kAuTicks": 8, "kAuCats": 6, "kAuPicks": 28, "Browser::kRows": 8}, 0
for item in re.search(r"kVolume = 0,.*?kNumParams", code, re.S).group(0).split(","):
    m = re.match(r"\s*(\w+)(?:\s*=\s*(.+?))?\s*$", item, re.S)
    if m.group(2):
        n = sum(int(t) if t.isdigit() else P.get(t, consts.get(t)) for t in re.split(r"\s*\+\s*", m.group(2)))
    P[m.group(1)] = n
    n += 1
SLOTS = [P["kSlot%d" % i] for i in range(1, 18)] + [P["kSlot17"] + i for i in range(1, 16)]   # as slotAt() in the source


def entry(name, kind, data, param, rect):
    return {"version": 2, "componentData": {"version": 1, "name": name, "type": kind, "data": data},
            "handle remapping": {"version": 1, "map": [{"key": "Data", "value": "Parameter %d" % param}]},
            "bounds": {"version": 1, "acceptsHWFocus": "No", "showWhenDataModelInvalid": "Show", "whenVisible": "Always",
                       "boundsType": "Absolute", "bounds": "%d %d %d %d" % rect}}


def label(param, x, y, w, h, size, colour="ffffffff", align="left", text=None):
    data = {"version": 1,
            "textStyle": {"version": 1, "font": {"version": 1, "name": "Titillium Web", "style": "SemiBold", "height": float(size)},
                          "colour": colour, "justification": {"left": "left verticallyCentred", "centre": "horizontallyCentred verticallyCentred", "right": "right verticallyCentred"}[align], "case": "Original"},
            "type": "Text" if text else "Value", "handleName": "Data"}
    if text:
        data["text"] = text
    return entry(text or "text %d" % param, "Label", data, param, (x, y, w, h))


def touch(param, x, y, w, h, button=1, group=1):
    return entry("touch %d %d" % (param, button), "Button", {"version": 2, "onImage": "hit_area.png", "offImage": "hit_area.png", "buttonId": button,
                 "numButtonsInGroup": group, "handleName": "Data", "gestureBehaviour": "Instant"}, param, (x, y, w, h))


def focus_list(key, param, x, y, w, h, rows, actions=(), more=(), wide=None):
    """A list that takes the hardware focus as a whole: tap it once, then the main encoder changes `param`.
    rows: (handle, buttonId, group, y, height) of the touch areas; more: (handle, param) of the other handles used inside."""
    def inside(name, kind, data, handle, rect, visible="Always"):
        e = entry(name, kind, data, 0, rect)
        e["handle remapping"]["map"] = [{"key": "Data", "value": handle}] if handle not in (None, "Data") else []
        e["bounds"]["whenVisible"] = visible
        return e
    ring = next(c for d in tui["pageData"]["componentDefinitions"]["localComponentDefinitions"] for c in d["value"]["componentsData"]
                if c["componentData"]["type"] == "Focus")["componentData"]["data"]
    children = [inside("focus", "Focus", ring, None, (0, 0, w, h), "WhenFocussed")]
    for i, (handle, button, group, ry, rh) in enumerate(rows):
        children.append(inside("row %d" % (i + 1), "Button", touch(0, 0, 0, 1, 1, button, group)["componentData"]["data"], handle, (0, ry, wide or w, rh)))
    acts = [{"version": 1, "onAction": on, "handler": what, "handleName": handle, "additionalData": ""} for on, what, handle in (("Mouse Down", "Q-Link", "Data"),) + tuple(actions)]
    model = tui["pageData"]["componentDefinitions"]["localComponentDefinitions"][0]["value"]
    tui["pageData"]["componentDefinitions"]["localComponentDefinitions"].append({"key": key, "value": dict(model, actions=acts, componentsData=children)})
    e = entry(key, key, {"version": 1, "handleName": "Data"}, param, (x, y, w, h))
    e["handle remapping"]["map"] += [{"key": k, "value": "Parameter %d" % p} for k, p in more]
    e["bounds"]["acceptsHWFocus"] = "Yes"
    return e


# The buttons below the screen, from left to right, and the pages of each: another press opens the next one. The MPC has room for 6
# buttons, so TRACKS is always there. One button can have 8 pages at most. Coming from another button, its first page opens.
# From a button's second page on, the name below the screen is that of the page. About 8 letters fit.
TABS = (("TRACKS", ("TRACKS", "TRACKS 2", "LIVE")), ("SONG/GRV", ("SONG", "BEATS", "GROOVE")), ("SOUND/REC", ("SOUNDS", "RECORD", "M GROUPS")),
        ("LFO/AUTO", ("LFO", "AUTO")), ("MIX/FX", ("MIXER", "MIXER 2", "PUNCH", "COMP")), ("QL/SETUP", ("Q-LINKS", "Q-LINKS 2", "SETUP")))
where = {page: (key, sub) for key, (_, its) in enumerate(TABS) for sub, page in enumerate(its)}   # page: (button, sub-page), both counted from 0
LAYERS = ("ADD", "RENAME", "NAME", "LAYOUT")   # made like pages, but at the end they are put on top of other pages and are no pages of their own
assert len(TABS) <= 6 and all(len(its) <= 8 for _, its in TABS)


def goto(page, x, y, w, h):
    """Opens another page of the same button below the screen."""
    key, n = where[page]
    e = touch(0, x, y, w, h, n, len(TABS[key][1]))
    e["componentData"]["name"] = "to page " + page
    e["handle remapping"]["map"] = [{"key": "Data", "value": "CurrentSubTab"}]
    return e


shutil.rmtree(OUT, ignore_errors=True)
shutil.copytree(SRC, OUT)
path = os.path.join(OUT, "TUI.json")
tui = json.load(open(path))
tabs = {t["tabName"]: t["componentDefinition"]["componentsData"] for t in tui["pageData"]["tabs"]}

rs = tui["pageData"]["replacementStrings"]
if not any(r["key"] == "Parameter %d" % P["kTrack"] for r in rs):   # makes the 16 tiles a group of 16 buttons
    rs.append({"key": "Parameter %d" % P["kTrack"], "value": ["T%d" % i for i in range(1, 17)]})
rs.append({"key": "Parameter %d" % P["kLayLayer"], "value": ["1 - 16", "17 - 32"]})
rs.append({"key": "Parameter %d" % P["kAuScope"], "value": ["PATTERN", "SONG"]})
rs.append({"key": "Parameter %d" % P["kAuAdd"], "value": ["CURVES", "ADD"]})
rs += [{"key": "Parameter %d" % P["kNameOpen"], "value": ["OFF", "ON"]}, {"key": "Parameter %d" % P["kLayOpen"], "value": ["OFF", "ON"]}, {"key": "Parameter %d" % P["kTrNameOpen"], "value": ["OFF", "ON"]}, {"key": "Parameter %d" % P["kGrTurn"], "value": ["DEPTH", "VELOCITY", "TIMING"]}]
RATES = ["OFF", "1/4", "1/8", "1/16", "1/32", "1/8 T", "1/16 T"]
rs += [{"key": "Parameter %d" % P[k], "value": RATES} for k in ("kLiveGrid", "kLiveRepeat")]

t = tabs["TRACKS"]
t += [label(P["kInfo"], 482, 4, 770, 40, 28), label(P["kHereText"], 752, 4, 500, 40, 24, "ffa0a0a6", "right")]
t.append(label(P["kBarInfo"], 552, 313, 166, 38, 28, align="centre"))
t += [label(P["kSpeedText"], 880, 320, 93, 36, 26, align="centre"), label(P["kSwingText"], 1111, 320, 93, 36, 26, align="centre")]
for i in range(16):
    y = 8 + 38 * i
    t.append(label(P["kName1"] + i, 72, y, 306, 35, 24))
    t.append(label(P["kLenOf1"] + i, 314, y, 120, 35, 24, "ffffffff", "right"))
for i in range(8):
    t.append(label(P["kBarText1"] + i, 466 + 86 * (i % 4), 54 + 117 * (i // 4), 80, 34, 26, align="centre"))
# touch areas last: they must be on top. The list is the only thing here that takes the focus, so the main encoder belongs to it.
t.append(focus_list("drumList", P["kTrackWheel"], 10, 4, 438, 613, [("Tap%d" % (i + 1), 1, 1, 3 + 38 * i, 38) for i in range(16)], [("Enter Pressed", "Toggle Switch", "Press")],
                    [("Tap%d" % (i + 1), P["kListTap1"] + i) for i in range(16)] + [("Press", P["kMixPress"])]))
for i in range(8):
    t.append(touch(P["kBarTap1"] + i, 466 + 86 * (i % 4), 54 + 117 * (i // 4), 80, 111))
SIX, EIGHT = [466 + 134 * i for i in range(6)], [466, 574, 670, 778, 874, 982, 1078, 1174]   # as in make_ui.py
t += [touch(P["kGroupDown"], 466, 288, 80, 72), touch(P["kKey0"], 552, 288, 80, 72), touch(P["kKeyDel"], 638, 288, 80, 72), touch(P["kGroupUp"], 724, 288, 80, 72)]
t += [touch(P[k], x, 296, 58, 68) for k, x in (("kSlower", 818), ("kFaster", 977), ("kSwingLess", 1049), ("kSwingMore", 1208))]
t += [touch(P[k], EIGHT[i], 372, 90, 72) for i, k in ((0, "kOwnLen"), (2, "kDouble"), (3, "kCopy"), (4, "kPaste"), (5, "kClear"), (6, "kUnlock"), (7, "kClearAll"))]
t += [touch(P[k], SIX[i], 462, 128, 72) for i, k in enumerate(("kMute", "kSolo", "kFollow", "kFullVel", "kStepCopy"))]
t += [touch(P["kUndo"], SIX[1], 544, 128, 72), touch(P["kRedo"], SIX[2], 544, 128, 72), touch(P["kNewPattern"], SIX[3], 544, 396, 72)]

# LENGTH: tapped, it takes the focus, and the next pad is the last step. The main encoder turns it. A double tap or a push of the
# encoder makes a keypad of the keys of the bars.
t.append(label(P["kLenText"], 574, 397, 90, 38, 28, align="centre"))
lenField = focus_list("lenField", P["kLenWheel"], 574, 372, 90, 72, [], [("Mouse Down", "Toggle Switch", "Mode"), ("Double Click", "Toggle Switch", "Keys"), ("Enter Pressed", "Toggle Switch", "Keys")],
                      [("Mode", P["kLenMode"]), ("Keys", P["kKeypad"])])
t.append(lenField)

# LIVE: the same drum list, so that the main encoder chooses the drum here too
t = tabs["LIVE"]
t += [label(P["kInfo"], 482, 4, 770, 40, 28), label(P["kHereText"], 752, 4, 500, 40, 24, "ffa0a0a6", "right")]
for i in range(16):
    t += [label(P["kName1"] + i, 72, 8 + 38 * i, 306, 35, 24), label(P["kLenOf1"] + i, 314, 8 + 38 * i, 120, 35, 24, "ffffffff", "right")]
t.append(label(P["kLvText"], 1268, 600, 8, 8, 8, GREY))   # empty, as on MIXER: so Steg knows that LIVE is on the screen
t += [label(0, 468, 214, 500, 34, 24, GREY, text="QUANTIZE  (Q-Link 2)"), label(0, 468, 306, 500, 34, 24, GREY, text="NOTE REPEAT  (Q-Link 1)")]
for i, line in enumerate(("Choose a track on the left, then tap LIVE. Steg counts in and runs, even without PLAY.", "PADS, ONE TRACK: any pad plays the chosen track. 16 TRACKS: pad 1 plays track 1, also with LIVE off.",
                          "Each hit sets a step where Steg is now. QUANTIZE pulls it to the grid, OFF keeps your timing.", "NOTE REPEAT: hold a pad, and the hits go on at this rate. Q-Link 3: metronome volume.")):
    t.append(label(0, 484, 408 + 26 * i, 768, 28, 23, "ffd0d0d4", text=line))
t.append(focus_list("liveList", P["kTrackWheel"], 10, 4, 438, 613, [("Tap%d" % (i + 1), 1, 1, 3 + 38 * i, 38) for i in range(16)], [("Enter Pressed", "Toggle Switch", "Press")],
                    [("Tap%d" % (i + 1), P["kTrackTap1"] + i) for i in range(16)] + [("Press", P["kMixPress"])]))
t += [*(touch(P[k], 466 + 161 * i, 52, 154, 90) for i, k in enumerate(("kLive", "kLivePads", "kLiveCountIn", "kLiveClick"))), touch(P["kUndo"], 466, 528, 128, 84), touch(P["kRedo"], 597, 528, 128, 84),
      touch(P["kLiveClear"], 735, 528, 259, 84), touch(P["kFullVel"], 1004, 528, 259, 84)] + [touch(P["kStep1"] + i, 466 + 50 * i, 150, 48, 60) for i in range(16)]

# Q-LINKS: a knob for each slot. The MPC never asks for a parameter's name twice, so the name shown is the value of another parameter.
parts = tui["pageData"]["componentDefinitions"]["localComponentDefinitions"]
slot = json.loads(json.dumps(next(d["value"] for d in parts if d["key"] == "knobUni")))
for c in slot["componentsData"]:
    if c["componentData"]["name"] in ("name", "value"):
        c["componentData"]["data"].update(type="Value")
        c["handle remapping"]["map"] = [{"key": "Data", "value": "Name" if c["componentData"]["name"] == "name" else "Text"}]
parts.append({"key": "slotKnob", "value": slot})
for n, t in enumerate((tabs["Q-LINKS"], tabs["Q-LINKS 2"])):
    t += [label(P["kTrackText"], 23, 14, 400, 38, 28), label(P["kInfo"], 430, 14, 355, 38, 27, "ffd0d0d4"), *(touch(P["kLayOpen"], 797 + 117 * i, 2, 112, 62, 1, 2) if page == "LAYOUT" else goto(page, 797 + 117 * i, 2, 112, 62) for i, page in enumerate(("Q-LINKS", "Q-LINKS 2", "LAYOUT", "SETUP")))]
    for i in range(16):   # Q-Link 1 is at the bottom left, as on the MPCs with 4 x 4 of them
        s = n * 16 + i
        e = entry("slot %d" % (s + 1), "slotKnob", {"version": 1, "handleName": "Data"}, SLOTS[s], (23 + 320 * (i % 4), 492 - 139 * (i // 4), 278, 107))
        e["handle remapping"]["map"] += [{"key": "Name", "value": "Parameter %d" % (P["kSlotName1"] + s)}, {"key": "Text", "value": "Parameter %d" % (P["kSlotText1"] + s)}]
        e["bounds"].update(acceptsHWFocus="Yes", showWhenDataModelInvalid="Hide")
        t.append(e)

t = tabs["LAYOUT"]
t += [label(P["kLayText"], 23, 14, 760, 38, 28), label(0, 23, 256, 1230, 36, 24, "ffd0d0d4", text="Turn a Q-Link or tap its place above. Then tap the parameter it should turn."),
      touch(P["kLayLayer"], 797, 2, 150, 62, 0, 2), touch(P["kLayLayer"], 953, 2, 150, 62, 1, 2), touch(P["kLayOpen"], 1109, 2, 150, 62, 0, 2)]
for i in range(16):
    x, y = 17 + 157 * (i % 8), 74 + 90 * (i // 8)
    t += [label(P["kPlaceText1"] + i, x + 4, y + 34, 142, 36, 24, align="centre"), touch(P["kPlace1"] + i, x, y, 150, 84)]
picks = next(p for p in json.load(open(os.path.join(HERE, "ui.json")))["pages"] if p["name"] == "LAYOUT")["art"]
pick = lambda n: P["kPick1"] + n - 1 if n <= 28 else P["kPick29"] + n - 29 if n <= 30 else P["kPick31"]   # as pickParam() in the source
t += [touch(pick(int(a["image"][4:-4])), a["x"], a["y"], a["w"], a["h"]) for a in picks if a["image"].startswith("pick")]
t += [touch(P[k], 17 + 418 * i, 558, 410, 62) for i, k in enumerate(("kLaySave", "kLayLoad", "kLayFactory"))]

t = tabs["SOUNDS"]
t += [label(P["kWhere"], 372, 43, 340, 48, 26), label(P["kPageText"], 716, 43, 140, 48, 22, GREY, "right"),
      touch(P["kAllExpansions"], 21, 42, 190, 50), touch(P["kDrives"], 215, 42, 138, 50), label(P["kInfo"], 893, 3, 368, 36, 26, GREY),
      label(P["kMessage"], 905, 284, 352, 44, 23, "ff54e8ac"), label(0, 893, 332, 170, 56, 26, GREY, text="To track"), label(P["kTrackText"], 1012, 333, 244, 54, 24),
      *(label(0, 893, 464 + 28 * i, 368, 28, 23, GREY, text=text) for i, text in enumerate(("Tap or main encoder: listen.", "LOAD: a sample goes to this track,", "a kit fills all 16 tracks."))),
      goto("RECORD", 893, 552, 179, 60), goto("M GROUPS", 1082, 552, 179, 60)]
for i in range(8):
    t.append(label(P["kRowText1"] + i, 90, 100 + 63 * i, 765, 56, 30))
t.append(focus_list("fileList", P["kWheel"], 19, 96, 854, 505, [("Row%d" % (i + 1), 1, 1, 63 * i, 63) for i in range(8)], [("Enter Pressed", "Toggle Switch", "Load")],
                    [("Row%d" % (i + 1), P["kRow1"] + i) for i in range(8)] + [("Load", P["kLoad"])]))
t += [touch(P["kUp"], 893, 45, 368, 60), touch(P["kPageUp"], 893, 115, 179, 60), touch(P["kPageDown"], 1082, 115, 179, 60), touch(P["kLoad"], 893, 195, 368, 84),
      touch(P["kTrackDown"], 893, 396, 179, 60), touch(P["kTrackUp"], 1082, 396, 179, 60)]

t = tabs["M GROUPS"]
t.append(label(0, 23, 4, 1240, 38, 25, "ffd0d0d4", text="Choose a group, then tap its tracks. A track cuts off the others in its group."))
t += [label(P["kInfo"], 1000, 4, 261, 38, 25, GREY, "right")]
for i in range(16):
    x, y = 23 + 310 * (i % 4), 150 + 100 * (i // 4)
    t += [label(P["kName1"] + i, x + 60, y + 12, 236, 36, 22), label(P["kDrumText1"] + i, x + 60, y + 48, 236, 34, 22, "ff8fe8c4")]
t += [goto("SOUNDS", 23, 556, 302, 60), goto("RECORD", 333, 556, 302, 60)]
t += [touch(P["kGroupTap1"] + i, 23 + 155 * i, 48, 148, 80) for i in range(8)]
t += [touch(P["kDrumTap1"] + i, 23 + 310 * (i % 4), 150 + 100 * (i // 4), 302, 94) for i in range(16)]

t = tabs["LFO"]
t[:] = [c for c in t if c["componentData"]["name"] != "Depth"]
def small(kind, w, h=107):   # a knob for the narrow fields of this page
    c = json.loads(json.dumps(next(d["value"] for d in parts if d["key"] == kind)))
    for e in c["componentsData"]:
        name = e["componentData"]["name"]
        if name in ("name", "value"):
            e["componentData"]["data"]["textStyle"]["font"]["height"] = 24.0 if name == "name" else 26.0
            e["bounds"]["bounds"] = "104 %d %d %d" % ((14, w - 106, 34) if name == "name" else (50, w - 106, 40))
        elif name == "focus":
            e["bounds"]["bounds"] = "0 0 %d %d" % (w, h)
    parts.append({"key": kind + " %d" % w, "value": c})
def dial(k, kind, w, x, y, h=107):
    small(kind, w, h) if not any(d["key"] == kind + " %d" % w for d in parts) else None
    e = entry(k, kind + " %d" % w, {"version": 1, "handleName": "Data"}, P[k], (x, y, w, h))
    e["bounds"].update(acceptsHWFocus="Yes", showWhenDataModelInvalid="Hide")
    return e
t += [label(P["kLfoTitle"], 35, 112, 100, 38, 28, GREY), label(P["kInfo"], 135, 112, 172, 38, 22, "ffd0d0d4", "right")]
t += [dial(k, "knobUni", 280, 27, 152 + 115 * i) for i, k in enumerate(("kLfoWave", "kLfoSpeed", "kLfoRestart", "kLfoPhase"))]
t += [dial(k, "knobBi" if k in ("kModDepth", "kModOffset") else "knobUni", w, x, 493) for k, x, w in (("kModLfo", 341, 146), ("kModTrack", 489, 200), ("kModGoal", 691, 206), ("kModDepth", 899, 180), ("kModOffset", 1081, 180))]
for i in range(8):
    x = 17 + 157 * i
    t += [label(0, x + 14, 14, 50, 34, 27, text=str(i + 1)), label(P["kLfoText1"] + i, x + 6, 54, 138, 34, 24, align="centre"), touch(P["kLfoTap1"] + i, x, 6, 150, 92)]
for i in range(5):
    y = 111 + 57 * i
    t += [label(P["kModFrom1"] + i, 362, y, 90, 52, 27), label(P["kModTo1"] + i, 470, y, 510, 52, 27), label(P["kModBy1"] + i, 980, y, 258, 52, 27, align="right")]
t.append(focus_list("modList", P["kModWheel"], 335, 106, 930, 299, [("Row%d" % (i + 1), 1, 1, 5 + 57 * i, 57) for i in range(5)], (), [("Row%d" % (i + 1), P["kModRow1"] + i) for i in range(5)]))
t += [touch(P[k], x, 410, w, 58) for k, x, w in (("kModAdd", 335, 380), ("kModRemove", 723, 270), ("kModPrev", 1001, 128), ("kModNext", 1137, 128))]

t = tabs["RECORD"]
def place(t, name, x, y):   # a control of the SDK, with the keys lying on it
    own = [c for c in t if c["componentData"]["name"] == name or c["componentData"]["name"].startswith(name + " seg")]
    was = [[int(v) for v in c["bounds"]["bounds"].split()] for c in own]
    for c, (cx, cy, cw, ch) in zip(own, was):
        c["bounds"]["bounds"] = "%d %d %d %d" % (cx + x - was[0][0], cy + y - was[0][1], cw, ch)
for name, x, y in (("Input", 478, 504), ("Starts", 762, 504)):
    place(t, name, x, y)
for name in ("uni", "bi"):   # the SDK's knobs smaller, picture by picture: the MPC draws a strip at its own size
    strip = Image.open(os.path.join(SRC, "knob_%s.png" % name)).convert("RGBA")
    w, n = strip.width, strip.height // strip.width
    small_strip = Image.new("RGBA", (56, 56 * n))
    for i in range(n):
        small_strip.paste(strip.crop((0, w * i, w, w * i + w)).resize((56, 56), Image.LANCZOS), (0, 56 * i))
    small_strip.save(os.path.join(OUT, "rec_knob_%s.png" % name))
RECS = ("kStart", "kEnd", "kFadeIn", "kFadeOut", "kStretch", "kRecGain")
for kind in ("knobUni", "knobBi"):   # six in a row: the name above the knob, the value below it
    small(kind, 128)
    for e in parts[-1]["value"]["componentsData"]:
        name = e["componentData"]["name"]
        e["bounds"]["bounds"] = {"name": "0 0 128 28", "value": "0 83 128 32", "focus": "0 0 128 115"}.get(name, "36 27 56 56")
        if name in ("name", "value"):
            e["componentData"]["data"]["textStyle"]["justification"] = "horizontallyCentred verticallyCentred"
        elif name == "knob":
            e["componentData"]["data"]["filmStrip"] = "rec_knob_%s.png" % kind[4:].lower()
        elif name == "focus":
            e["componentData"]["data"]["backgroundInset"] = 1.0   # around the name and the value
t += [dial(k, "knobBi" if k == "kRecGain" else "knobUni", 128, 474 + 131 * i, 388, 115) for i, k in enumerate(RECS)]
t += [label(P["kTrackText"], 482, 4, 330, 40, 28), label(P["kRecText"], 780, 4, 470, 40, 25, "ff8fe8c4", "right")]
t += [label(0, 1050, 508, 96, 34, 24, "ffa0a0a4", text="Listen"), label(0, 1156, 508, 96, 34, 24, "ffa0a0a4", text="Gain")]
for i in range(16):
    y = 8 + 38 * i
    t += [label(P["kName1"] + i, 72, y, 350, 35, 24)]
t.append(focus_list("recList", P["kTrackWheel"], 10, 4, 438, 613, [("Tap%d" % (i + 1), 1, 1, 3 + 38 * i, 38) for i in range(16)], [("Enter Pressed", "Toggle Switch", "Press")],
                    [("Tap%d" % (i + 1), P["kTrackTap1"] + i) for i in range(16)] + [("Press", P["kRec"])]))
rename = touch(P["kNameOpen"], 1147, 288, 117, 84, 1, 2)
t.append(rename)
t += [touch(P["kRec"], 466, 288, 150, 84), touch(P["kRecPlay"], 622, 288, 150, 84), touch(P["kRecCrop"], 778, 288, 117, 84), touch(P["kRecNorm"], 901, 288, 117, 84), touch(P["kRecUndo"], 1024, 288, 117, 84),
      touch(P["kRecMonitor"], 1046, 545, 100, 60), touch(P["kRecAuto"], 1152, 545, 100, 60)]

t = tabs["SONG"]
t += [label(0, 23, 4, 210, 38, 27, "ffffffff", text="PATTERNS"), label(P["kSongText"], 424, 4, 660, 38, 26), label(0, 624, 406, 90, 30, 22, GREY, "centre", "LENGTH"), label(P["kPartBars"], 624, 435, 90, 36, 22, align="centre"),
      label(0, 826, 406, 90, 30, 22, GREY, "centre", "SWING"), label(P["kPartSwing"], 826, 435, 90, 36, 22, align="centre"),
      touch(P["kNameOpen"], 15, 556, 388, 68, 1, 2)]
for i in range(6):
    y = 52 + 57 * i
    t += [label(P["kPatText1"] + i, 40, y, 220, 52, 27), label(P["kPatInfo1"] + i, 180, y, 200, 52, 25, align="right"),
          label(P["kPartText1"] + i, 442, y, 250, 52, 27), label(P["kPartInfo1"] + i, 690, y, 492, 52, 25, align="right")]
for i in range(16):
    t.append(label(P["kName1"] + i, 427 + int(106.6 * (i % 8)), 518 + 72 * (i // 8), 84, 28, 22))
t += [focus_list("patternList", P["kPatWheel"], 15, 48, 388, 346, [("Row%d" % (i + 1), 1, 1, 3 + 57 * i, 57) for i in range(6)], [("Enter Pressed", "Toggle Switch", "Add")],
                 [("Row%d" % (i + 1), P["kPatRow1"] + i) for i in range(6)] + [("Add", P["kPatAdd"])]),
      focus_list("songList", P["kPartWheel"], 416, 48, 848, 346, [("Row%d" % (i + 1), 1, 1, 3 + 57 * i, 57) for i in range(6)], (),
                 [("Row%d" % (i + 1), P["kPartRow1"] + i) for i in range(6)] + [("Loop%d" % (i + 1), P["kPartLoop1"] + i) for i in range(6)], 768)]
# the loop keys lie in the song's list, on top of its rows, so the green frame goes around them too
for i in range(6):
    e = touch(0, 769, 3 + 57 * i, 74, 56)
    e["componentData"]["name"] = "loop %d" % (i + 1)
    e["handle remapping"]["map"] = [{"key": "Data", "value": "Loop%d" % (i + 1)}]
    next(d["value"]["componentsData"] for d in parts if d["key"] == "songList").append(e)
t += [touch(P[k], x, y, w, h) for k, x, y, w, h in (
    ("kPatPrev", 238, 0, 80, 48), ("kPatNext", 322, 0, 80, 48), ("kPartPrev", 1099, 0, 80, 48), ("kPartNext", 1183, 0, 80, 48), ("kPatAdd", 15, 404, 388, 72),
    ("kPatEdit", 15, 484, 125, 68), ("kPatUpdate", 146, 484, 125, 68), ("kPatDelete", 277, 484, 125, 68), ("kSongOn", 416, 404, 150, 72), ("kBarsLess", 572, 404, 50, 72),
    ("kBarsMore", 716, 404, 50, 72), ("kPartSwingLess", 774, 404, 50, 72), ("kPartSwingMore", 918, 404, 50, 72), ("kPartUp", 976, 404, 80, 72), ("kPartDown", 1060, 404, 90, 72), ("kPartRemove", 1154, 404, 110, 72))]
t += [touch(P["kMuteTap1"] + i, 416 + int(106.6 * (i % 8)), 484 + 72 * (i // 8), 102, 68) for i in range(16)]

t = tabs["BEATS"]
t += [label(0, 23, 4, 150, 40, 27, text="STYLES"), label(0, 357, 4, 300, 40, 27, text="BEATS"), label(P["kBtText"], 898, 6, 354, 40, 25), label(P["kBtMissing"], 898, 53, 354, 36, 21, "ffff6ab2"),
      label(0, 884, 346, 380, 34, 23, GREY, text="YOUR OWN BEATS")]
t += [label(0, 884, 528 + 31 * i, 380, 32, 22, "ffd0d0d4", text=x) for i, x in enumerate(("Tap or main encoder: listen.", "LOAD puts it on TRACKS. Your sounds,", "knobs and tempo stay as they are."))]
for i in range(10):
    y = 53 + 57 * i
    t += [label(P["kBtStyleText1"] + i, 40, y, 280, 52, 27), label(P["kBtText1"] + i, 374, y, 290, 52, 28, GLASS), label(P["kBtInfo1"] + i, 600, y, 246, 52, 24, "ff8ce4bc", "right")]
t += [focus_list("beatStyles", P["kBtStyleWheel"], 15, 48, 322, 574, [("Row%d" % (i + 1), 1, 1, 3 + 57 * i, 57) for i in range(10)], (), [("Row%d" % (i + 1), P["kBtStyleRow1"] + i) for i in range(10)]),
      focus_list("beatList", P["kBtWheel"], 349, 48, 522, 574, [("Row%d" % (i + 1), 1, 1, 3 + 57 * i, 57) for i in range(10)], [("Enter Pressed", "Toggle Switch", "Load")],
                 [("Row%d" % (i + 1), P["kBtRow1"] + i) for i in range(10)] + [("Load", P["kBtLoad"])])]
t += [touch(P[k], x, y, w, h) for k, x, y, w, h in (
    ("kBtStylePrev", 177, 0, 80, 47), ("kBtStyleNext", 257, 0, 80, 47), ("kBtPrev", 711, 0, 80, 47), ("kBtNext", 791, 0, 80, 47), ("kBtPlay", 884, 98, 380, 76), ("kBtLoad", 884, 182, 380, 84),
    ("kBtNew", 884, 274, 380, 66), ("kBtSave", 884, 386, 380, 66), ("kBtDelete", 1078, 460, 186, 60))]
t += [touch(P["kNameOpen"], 884, 460, 186, 60, 1, 2)]

# GROOVE: three keys choose what the 16 Q-Links turn, the depths of the drums, the velocities or the timing
STEP_X = [469 + int(49.6 * i) for i in range(16)]   # the same in make_ui.py
def pulled(kind, strip, w, h, way, value=None, frames=101):   # a picture of the value that is pulled with the finger; tapped, the main encoder turns it
    c = json.loads(json.dumps(next(d["value"] for d in parts if d["key"] == ("knobUni" if kind == "drumDepth" else "knobBi"))))
    c["actions"] = [a for a in c["actions"] if a["onAction"] != "Double Click"]
    c["componentsData"] = [e for e in c["componentsData"] if e["componentData"]["name"] in ("focus", "knob")]
    for e in c["componentsData"]:
        e["bounds"]["bounds"] = "0 0 %d %d" % (w, h)
        if e["componentData"]["name"] == "knob":
            e["componentData"]["data"] = {"version": 3, "knobType": "FilmStrip", "filmStrip": strip, "numFrames": frames, "invert": False, "dragOrientation": way, "handleName": "Data"}
        else:
            e["componentData"]["data"]["backgroundInset"] = 1.0
    c["componentsData"].sort(key=lambda e: e["componentData"]["name"] == "focus")   # its frame on top of the picture
    if value:
        e = label(0, 0, 0, w, h, value, align="centre")
        e["handle remapping"]["map"] = []
        c["componentsData"].append(e)
    parts.append({"key": kind, "value": c})
    shutil.copy(os.path.join(HERE, "assets", strip), OUT)
pulled("drumDepth", "gr_depth.png", 124, 31, "Horizontal", 21)
pulled("stepVel", "gr_vel.png", 47, 138, "Vertical")
pulled("stepTime", "gr_time.png", 47, 102, "Horizontal")
def pull(kind, param, x, y, w, h):
    e = entry("%s %d" % (kind, param), kind, {"version": 1, "handleName": "Data"}, param, (x, y, w, h))
    e["bounds"].update(acceptsHWFocus="Yes", showWhenDataModelInvalid="Hide")
    return e
small("knobUni", 190) if not any(d["key"] == "knobUni 190" for d in parts) else None
drums = focus_list("grooveDrums", P["kTrackWheel"], 10, 4, 438, 613, [("Tap%d" % (i + 1), 1, 1, 3 + 38 * i, 38) for i in range(16)], [("Enter Pressed", "Toggle Switch", "Press")],
                   [("Tap%d" % (i + 1), P["kTrackTap1"] + i) for i in range(16)] + [("Press", P["kGrPress"])], 300)
groove_styles = focus_list("grooveStyles", P["kGrStyleWheel"], 466, 48, 206, 220, [("Row%d" % (i + 1), 1, 1, 3 + 42 * i, 42) for i in range(5)], (), [("Row%d" % (i + 1), P["kGrStyleRow1"] + i) for i in range(5)])
styles = focus_list("grooveList", P["kGrWheel"], 678, 48, 280, 220, [("Row%d" % (i + 1), 1, 1, 3 + 42 * i, 42) for i in range(5)], (), [("Row%d" % (i + 1), P["kGrRow1"] + i) for i in range(5)])
t = tabs["GROOVE"]
t += [label(P["kGrName1"] + i, 72, 8 + 38 * i, 236, 35, 24) for i in range(16)]
t += [label(0, 480, 5, 88, 40, 23, text="STYLES"), label(P["kGrText"], 980, 153, 274, 36, 20), label(0, 968, 190, 296, 26, 19, GREY, text="THE Q-LINKS TURN"),
      label(0, 470, 270, 780, 32, 22, GREY, text="VELOCITY   up is louder, down is softer"), label(0, 470, 450, 780, 32, 22, GREY, text="TIMING   left is early, right is late")]
for i in range(5):
    t += [label(P["kGrText1"] + i, 697, 54 + 42 * i, 248, 36, 23, GLASS), label(P["kGrInfo1"] + i, 485, 54 + 42 * i, 176, 36, 21)]
t += [json.loads(json.dumps(drums)), json.loads(json.dumps(styles)), json.loads(json.dumps(groove_styles))]
t.append(dial("kGrAmount", "knobUni", 172, 967, 1, 98))
t += [pull("drumDepth", P["kGrDepth1"] + i, 316, 11 + 38 * i, 124, 31) for i in range(16)]
t += [pull("stepVel", P["kGrVel1"] + i, STEP_X[i], 306, 47, 138) for i in range(16)] + [pull("stepTime", P["kGrTime1"] + i, STEP_X[i], 486, 47, 102) for i in range(16)]
t += [touch(P["kGrStylePrev"], 567, 0, 53, 47), touch(P["kGrStyleNext"], 620, 0, 53, 47), touch(P["kGrNew"], 678, 0, 171, 47), touch(P["kGrPrev"], 850, 0, 54, 47), touch(P["kGrNext"], 904, 0, 54, 47), touch(P["kGrSave"], 1142, 2, 122, 96), touch(P["kGrDelete"], 1117, 100, 148, 48)]
t += [touch(P["kNameOpen"], 967, 100, 148, 48, 1, 2)] + [touch(P["kGrTurn"], 967 + 100 * i, 215, 98, 52, i, 3) for i in range(3)]

# AUTO and ADD, on the key of LFO
AX, AY, AW, AH = 396, 92, 864, 280   # as in make_ui.py
pulled("autoDraw", "au_clear.png", 54, 288, "Vertical", frames=2)
t = tabs["AUTO"]
t += [label(0, 24, 8, 180, 36, 24, GREY, text="AUTOMATION"), label(P["kAuCount"], 236, 8, 122, 36, 21, "ff9a9a9e", "right"), label(P["kAuTitle"], 400, 6, 480, 36, 25), label(P["kAuValue"], 860, 6, 396, 36, 24, "ffd6d6da", "right"),
      label(P["kAuText"], 16, 392, 348, 58, 18, "ffd0d0d4", "centre"), label(P["kAuWhere"], 944, 425, 208, 28, 20, align="centre")]
for i in range(5):
    y = 48 + 66 * i
    t += [label(P["kAuName1"] + i, 76, y + 4, 168, 30, 22), label(P["kAuWho1"] + i, 76, y + 30, 168, 26, 18, "ffb4c8be")]
t += [label(P["kAuTick1"] + i, AX + 5 + 108 * i, 56, 90, 26, 19, "ff9a9a9e") for i in range(8)]
t += [pull("autoDraw", P["kAuDraw1"] + i, AX + 54 * i, AY - 8, 54, 288) for i in range(16)]
t.append(focus_list("autoList", P["kAuWheel"], 10, 44, 360, 336, [], (), [("Row%d" % (i + 1), P["kAuRow1"] + i) for i in range(5)] + [("On%d" % (i + 1), P["kAuTap1"] + i) for i in range(5)]))
for i in range(10):   # a line has two parts: its light, and the rest
    e = touch(0, 4 + 62 * (i % 2), 4 + 66 * (i // 2), 290 if i % 2 else 60, 62)
    e["componentData"]["name"] = ("line %d" if i % 2 else "light %d") % (i // 2 + 1)
    e["handle remapping"]["map"] = [{"key": "Data", "value": ("Row%d" if i % 2 else "On%d") % (i // 2 + 1)}]
    next(d["value"]["componentsData"] for d in parts if d["key"] == "autoList").append(e)
t += [touch(P["kAuAdd"], 8, 462, 178, 72, 1, 2), touch(P["kAuScope"], 384, 399, 212, 62, 0, 2), touch(P["kAuScope"], 604, 399, 212, 62, 1, 2)]
t += [touch(P[k], x, y, w, h) for k, x, y, w, h in (("kAuLearn", 194, 462, 178, 72), ("kAuClear", 8, 544, 178, 72), ("kAuRemove", 194, 544, 178, 72), ("kAuPrev", 828, 399, 104, 62), ("kAuZoom", 938, 399, 220, 62), ("kAuNext", 1164, 399, 104, 62),
                                                    ("kAuRec", 384, 470, 212, 72), ("kAuCountIn", 604, 470, 212, 72), ("kAuPass", 828, 470, 216, 72), ("kAuSmooth", 1052, 470, 216, 72), ("kUndo", 384, 548, 212, 72), ("kRedo", 604, 548, 212, 72),
                                                    ("kAuCopy", 828, 548, 216, 72), ("kAuPaste", 1052, 548, 216, 72))]
t = tabs["ADD"]
t += [label(0, 26, 10, 260, 36, 25, GREY, text="ADD A CURVE"), label(P["kAuAddText"], 300, 10, 750, 36, 25, align="right"), touch(P["kAuAdd"], 1078, 4, 190, 50, 0, 2)]
t += [label(P["kMxName1"] + i, 48 + 152 * (i // 8), 196 + 53 * (i % 8), 100, 48, 20) for i in range(16)]
t += [label(P["kAuPickText1"] + i, 326 + 238 * (i % 4), 134 + 69 * (i // 4), 224, 62, 23, align="centre") for i in range(28)]
drumTaps = focus_list("autoDrums", P["kTrackWheel"], 4, 192, 308, 430, [], (), [("Tap%d" % (i + 1), P["kAuTrack1"] + i) for i in range(16)])
for i in range(16):
    e = touch(0, 4 + 152 * (i // 8), 4 + 53 * (i % 8), 146, 50)
    e["componentData"]["name"] = "drum %d" % (i + 1)
    e["handle remapping"]["map"] = [{"key": "Data", "value": "Tap%d" % (i + 1)}]
    next(d["value"]["componentsData"] for d in parts if d["key"] == "autoDrums").append(e)
t.append(drumTaps)
t += [touch(P["kAuAll"], 8, 134, 146, 58), touch(P["kAuSeveral"], 160, 134, 146, 58)]
t += [touch(P["kAuCat1"] + i, 8 + 212 * i, 62, 204, 62) for i in range(6)] + [touch(P["kAuPick1"] + i, 322 + 238 * (i % 4), 134 + 69 * (i // 4), 232, 64) for i in range(28)]

# MIXER: VOLUME and PUNCH LEVEL show the same 16 channels, PUNCH and COMP the two effects
def mixkeys(level=False):   # level: with PUNCH ALL
    out, x = [], 16
    for page, w in zip(("MIXER", "MIXER 2", "PUNCH", "COMP"), (130, 160, 170, 160)):
        out.append(goto(page, x, 540, w, 72))
        x += w + 8
    out.append(touch(P["kMxPads"], x, 540, 136, 72))
    out.append(label(P["kMxText"], 1244, 600, 8, 8, 8, GREY))   # empty. The MPC asks for it, so Steg knows that the page is on the screen
    return out + [pull("mxAll", P["kMxAll"], 812, 540, 210, 72)] if level else out
pulled("mxFader", "mx_fader.png", 44, 212, "Vertical", frames=77)
pulled("mxSend", "mx_none.png", 66, 34, "Horizontal", frames=2)
pulled("mxAll", "mx_all.png", 210, 72, "Horizontal", 24)
next(e for e in parts[-1]["value"]["componentsData"] if e["componentData"]["type"] == "Label")["bounds"]["bounds"] = "112 4 88 34"
for name in ("MIXER", "MIXER 2"):
    t = tabs[name]
    for i in range(16):
        x = 16 + 78 * i
        t += [label(P["kMxName1"] + i, x, 34, 74, 28, 18, "ffd0d0d4", "centre"), label(P["kMxVol1"] + i, x, 278, 74, 28, 19, align="centre"),
              # The text belongs to Punch Shown: the MPC reads a text again only when its own value changes, and PUNCH ALL leaves the 16 levels alone.
              label(P["kMxPunch1"] + i, x + 4, 330, 66, 34, 17, align="centre"),
              pull("mxFader", P["kMxVol1"] + i, x + 5, 66, 44, 212), pull("mxSend", P["kMxSend1"] + i, x + 4, 330, 66, 34),
              touch(P["kMxComp1"] + i, x + 4, 370, 66, 46), touch(P["kMxMute1"] + i, x + 4, 420, 66, 46), touch(P["kMxSolo1"] + i, x + 4, 470, 66, 46)]
    t += mixkeys(name == "MIXER 2")
def plain(k, kind, w, x, y):   # a knob with only its value: the name is on the page
    name = "%s value %d" % (kind, w)
    if not any(d["key"] == name for d in parts):
        small(kind, w) if not any(d["key"] == kind + " %d" % w for d in parts) else None
        c = json.loads(json.dumps(next(d["value"] for d in parts if d["key"] == kind + " %d" % w)))
        c["componentsData"] = [e for e in c["componentsData"] if e["componentData"]["name"] != "name"]
        for e in c["componentsData"]:
            if e["componentData"]["name"] == "value":
                e["bounds"]["bounds"] = "106 33 %d 40" % (w - 108)
        parts.append({"key": name, "value": c})
    e = dial(k, kind, w, x, y)
    e["componentData"]["type"] = name
    return e
PUNCHES = ("kPuAttack", "kPuSustain", "kPuBoom", "kPuTune", "kPuShack", "kPuShift", "kPuSpace", "kPuSize", "kPuSqueeze", "kPuDirt", "kPuMore", "kPuLevel")
COMPS = ("kCoThreshold", "kCoRatio", "kCoAttack", "kCoRelease", "kCoMakeup", "kCoMix", "kCoSide", "kCoHz", "kLiGain", "kLiCeiling")
tabs["PUNCH"] += [plain(k, "knobBi" if k in ("kPuAttack", "kPuSustain", "kPuShift") else "knobUni", 270, 30 + 314 * (i % 4), 42 + 174 * (i // 4)) for i, k in enumerate(PUNCHES)] + mixkeys()
tabs["COMP"] += [plain(k, "knobUni", 216, 30 + 226 * (i % 4), 160 + 160 * (i // 4)) for i, k in enumerate(COMPS[:8])] + [plain(k, "knobUni", 216, 962, 160 + 160 * i) for i, k in enumerate(COMPS[8:])]
tabs["COMP"] += [touch(P["kCoOn"], 814, 14, 110, 50), touch(P["kLiOn"], 1138, 14, 110, 50)] + mixkeys()

for page, words in (("NAME", "kNameText"), ("RENAME", "kPatNameText")):
    t = tabs[page]
    t.append(label(P[words], 40, 12, 880, 62, 42))
    for a in next(p for p in json.load(open(os.path.join(HERE, "ui.json")))["pages"] if p["name"] == page)["art"]:
        n, box = a["image"][:-4].split("name")[1], (a["x"], a["y"], a["w"], a["h"])
        t.append(touch(P["kNameOpen"], *box, 0, 2) if n == "DONE" else
                 touch(P["kNameKey1"] + int(n) - 1 if n.isdigit() else P[{"SPACE": "kNameSpace", "DELETE": "kNameDelete", "CLEAR": "kNameClear", "OLD": "kNameOld"}[n]], *box))

t = tabs["SETUP"]
made_here = list(t)
fields = ((15, 8, "PLAYING", "kInfo", ("Restart: all tracks go back to step 1", "after this many bars.")),
          (435, 8, "SENDS", "kSendText4", ("In a Return of the mixer, add the effect", "Steg Send, one for each send you use.")),
          (855, 8, "PADS", "kLightInfo", ("Wrong steps? Tap LEARN PADS, then hit", "pads 1 to 16. The lights work while Steg", "is on the screen.")),
          (15, 318, "COUNT-IN, SOUND", None, ("Count-In: set it like your MPC.", "PAD SOUND: hear each step that you set.", "TRACK SOUND: hear the track you choose.")),
          (435, 318, "MIDI OUT", "kMidiInfo", ("On the other track, set the MIDI input to", "Steg MIDI Out and choose its channel.", "Wrong pads with CH 10? CLASSIC PADS.")),
          (855, 318, "COLOUR, RESET", None, ("The colour of what plays or asks, for all", "projects. RESET makes all of Steg new.")))
for x, y, title, live, lines in fields:
    t.append(label(0, x + 20, y + 8, 110 if live else 300, 36, 26, GREY, text=title))
    if live:
        t.append(label(P[live], x + 130, y + 8, 260, 36, 22, align="right"))
    t += [label(0, x + 20, y + 203 + 30 * i, 378, 30, 22, "ffc4c4c8", text=text) for i, text in enumerate(lines)]
t[:] = [c for c in t if c["componentData"]["name"] not in ("Master", "Restart")]
t += [dial("kVolume", "knobUni", 190, 22, 78), dial("kRestart", "knobUni", 190, 220, 78)]
for name, x, y in (("Count-In", 20, 380), ("Pad Lights", 860, 70), ("MIDI Out", 440, 380)):
    own = [c for c in made_here if c["componentData"]["name"] == name or c["componentData"]["name"].startswith(name + " seg")]
    was = [[int(v) for v in c["bounds"]["bounds"].split()] for c in own]
    for c, (cx, cy, cw, ch) in zip(own, was):   # a switch and the keys lying on it move together
        c["bounds"]["bounds"] = "%d %d %d %d" % (cx + x - was[0][0], cy + y - was[0][1], cw, ch)
t += [touch(P[k], x, y, 112, 64) for k, x, y in (("kLearn", 1139, 110), ("kPadSound", 299, 376), ("kTrackSound", 299, 446), ("kMidiOnly", 719, 376), ("kClassic", 719, 446))]
t += [touch(P["kAccentTap1"] + i, 875 + 94 * i, 376, 88, 60) for i in range(4)] + [touch(P["kReset"], 875, 446, 370, 60)]
for i in range(3):
    t += [label(0, 455, 64 + 44 * i, 110, 40, 25, "ff9a9a9e", text="Send %d" % (i + 1)), label(P["kSendText1"] + i, 565, 64 + 44 * i, 260, 40, 25)]
# The drum list keeps the main encoder: it reaches over the whole page, and the keys of the page lie in it. A tap on any of them
# is then also a tap on the list, which gives it the focus. Its frame is only drawn around the drums.
for tab, name in (("TRACKS", "drumList"), ("RECORD", "recList"), ("LIVE", "liveList")):
    t = tabs[tab]
    frame = next(c for c in t if c["componentData"]["name"] == name)
    inner = next(d["value"]["componentsData"] for d in parts if d["key"] == name)
    for c in inner:
        fx, fy, fw, fh = (int(v) for v in c["bounds"]["bounds"].split())
        c["bounds"]["bounds"] = "%d %d %d %d" % (fx + 10, fy + 4, fw, fh)
    for c in [c for c in t if c["componentData"]["type"] == "Button" and c["componentData"]["name"].startswith("touch")]:
        t.remove(c)
        inner.append(c)
        own = c["handle remapping"]["map"][0]
        key = "Key " + own["value"].split()[1]
        if key not in [m["key"] for m in frame["handle remapping"]["map"]]:
            frame["handle remapping"]["map"].append({"key": key, "value": own["value"]})
        own["value"] = key
    frame["bounds"]["bounds"] = "0 0 1280 628"
    if tab == "RECORD":   # its knobs and switches lie on top of the list
        on_top = [c for c in t if c["componentData"]["name"].split(" seg")[0] in RECS + ("Input", "Starts") or c is rename]
        t[:] = [c for c in t if c is not frame and c not in on_top] + [frame] + on_top
# Two layers of Q-Links: TRACKS and Q-LINKS get a second sub-page each
pages = tui["pageData"]["tabs"]
first = pages[0]
second = json.loads(json.dumps(first).replace("qlinks1.png", "qlinks2.png"))
second["tabName"] = "TRACKS 2"
first["componentDefinition"]["componentsData"].append(goto("TRACKS 2", SIX[5], 462, 128, 72))
second["componentDefinition"]["componentsData"].append(goto("TRACKS", SIX[5], 462, 128, 72))
for page in (first, second):
    page["componentDefinition"]["componentsData"].append(goto("LIVE", SIX[0], 544, 128, 72))   # the key LIVE opens its page
tabs["LIVE"].append(goto("TRACKS", 1110, 52, 154, 90))
tabs["LIVE"] += [touch(P[k], 466 + 115 * i, y, 109, 56, i, 7) for k, y in (("kLiveGrid", 248), ("kLiveRepeat", 340)) for i in range(7)]
shutil.copy(os.path.join(HERE, "assets", "qlinks2.png"), OUT)
pages.insert(1, second)
pages.sort(key=lambda p: where[p["tabName"]] if p["tabName"] not in LAYERS else (99, LAYERS.index(p["tabName"])))
for page in pages:
    name = page["tabName"]
    page["fnKeyIndex"], page["fnKeySubIndex"] = where.get(name, (99, 0))   # the layers become parts of other pages below
    if name in where and where[name][1] == 0:
        page["tabName"] = TABS[where[name][0]][0]
    if name == "Q-LINKS 2":
        page["tabName"] = "Q-LINK 2"
    if name in ("Q-LINKS", "Q-LINKS 2"):   # the frames around the 4 Q-Links of a bank
        page["qlinkBoundsData"] = ["13 %d 1258 127" % (479 - 139 * i) for i in range(4)]   # in the order of the banks: Q-Links 1 to 4 are the bottom row (#4)
    if name == "GROOVE":   # no frames: what the Q-Links turn changes with the three keys, which show it
        page["qlinkBoundsData"] = []
    if name in ("MIXER", "MIXER 2"):   # Q-Links 1 to 4 are at the left
        page["qlinkBoundsData"] = ["%d %d 312 %d" % ((14 + 312 * i,) + ((62, 248) if name == "MIXER" else (326, 42))) for i in range(4)]
    if name == "PUNCH":
        page["qlinkBoundsData"] = ["14 %d 1252 172" % (4 + 174 * i) for i in range(3)]
    if name == "COMP":
        page["qlinkBoundsData"] = ["22 130 914 148", "22 290 914 148", "954 130 304 308"]
    if name == "LFO":
        page["qlinkBoundsData"] = ["19 150 300 466", "339 484 741 126", "1080 484 182 126"]   # the last one: Offset, Q-Link 9
    if name == "RECORD":
        page["qlinkBoundsData"] = ["472 385 525 119", "996 385 266 119"]   # Input and Starts, Q-Links 7 and 8, lie elsewhere
    if name == "SETUP":
        page["qlinkBoundsData"] = ["18 74 402 115"]

# Every key that does something at once looks pushed in for a moment after a tap: see tapped() in the source. A darker cap in the shadow
# of its frame, and a green line around it. Switches that stay on are left out, their light shows the tap.
ACCENTS = 4   # as PALETTE in make_ui.py
SWITCHES = {P["kAccentTap1"] + i for i in range(ACCENTS)} | {P[k] for k in ("kClassic", "kFollow", "kFullVel", "kLearn", "kLenMode", "kKeypad", "kMidiOnly", "kOwnLen", "kPadSound", "kTrackSound", "kMxPads", "kSongOn", "kStepCopy", "kCoOn", "kLiOn", "kLive", "kLiveClick", "kLiveCountIn", "kLivePads", "kAuZoom", "kAuCountIn", "kAuPass", "kAuLearn", "kAuAdd", "kRecAuto")} | {P["kStep1"] + i for i in range(16)} | {P["kMxComp1"] + i for i in range(16)}
ART = {p["name"]: p.get("art", []) for p in json.load(open(os.path.join(HERE, "ui.json"), encoding="utf-8"))["pages"]}
def pushed(size, box):
    name, k = "push_%dx%d_%d_%d_%d_%d.png" % (size + box), 4
    if not os.path.exists(os.path.join(OUT, name)):
        big = (size[0] * k, size[1] * k)
        x, y, w, h = (v * k for v in box)
        edge, r = (4, 10) if box[3] > 45 else (2, 6)
        def mask(d, low=0):
            m = Image.new("L", big, 0)
            ImageDraw.Draw(m).rounded_rectangle((x + d * k, y + d * k, x + w - 1 - d * k, y + h - 1 - (d + low) * k), (r + edge - d) * k, fill=255)
            return m
        im = Image.new("RGBA", big, (0, 0, 0, 0))
        cap = mask(edge, 1)
        im.paste((0, 0, 0, 105), (0, 0), cap)
        deep = ImageChops.multiply(ImageChops.invert(ImageChops.offset(cap, 0, 5 * k)).filter(ImageFilter.GaussianBlur(4 * k)), cap)
        im = Image.alpha_composite(im, Image.merge("RGBA", [Image.new("L", big, 0)] * 3 + [deep.point(lambda v: v * 200 // 255)]))
        im.paste((84, 232, 172, 255), (0, 0), ImageChops.subtract(mask(edge - 1.5), mask(edge + .5, 1)))
        im.resize(size, Image.LANCZOS).save(os.path.join(OUT, name))
    return name
lying = [({"Q-LINK 2": "Q-LINKS 2", "TRACKS 2": "TRACKS", **{tab: its[0] for tab, its in TABS}}.get(p["tabName"], p["tabName"]), p["componentDefinition"]["componentsData"]) for p in pages]
lying += [({"drumList": "TRACKS", "recList": "RECORD", "liveList": "LIVE"}[d["key"]], d["value"]["componentsData"]) for d in parts if d["key"] in ("drumList", "recList", "liveList")]   # there the keys lie in the drum list
for name, keys_here in lying:
    for c in keys_here:
        d = c["componentData"]
        if not re.match(r"touch \d+ 1$", d["name"]) or d["data"]["numButtonsInGroup"] != 1 or int(d["name"].split()[1]) in SWITCHES or c["handle remapping"]["map"][0]["value"].split()[-1] != d["name"].split()[1]:
            continue
        x, y, w, h = map(int, c["bounds"]["bounds"].split())
        fits = [a for a in ART[name] if abs(2 * a["x"] + a["w"] - 2 * x - w) < 14 and abs(2 * a["y"] + a["h"] - 2 * y - h) < 14 and abs(a["w"] - w) < 15 and abs(a["h"] - h) < 15]
        a = min(fits, key=lambda a: abs(a["w"] - w) + abs(a["h"] - h)) if fits else {"x": x, "y": y, "w": w, "h": h}
        if not fits:
            print("no key under", name, d["name"], x, y, w, h)
        left, top = max(0, a["x"] - x), max(0, a["y"] - y)
        d["data"]["onImage"] = pushed((w, h), (left, top, min(a["w"], w - left), min(a["h"], h - top)))
# ADD lies over AUTO, the keyboard for names over SONG, BEATS, GROOVE and RECORD and LAYOUT over the two pages Q-LINKS. They are no pages of their own, so another press of
# the button below the screen opens only the real pages. What is on the page is there while the parameter is off, the layer while it is on.
copy = lambda o: json.loads(json.dumps(o))
by = {}
for (name, _), page in zip(lying, pages): by[name + " 2" if name == "TRACKS" and name in by else name] = page   # TRACKS has two
plate = copy(by["ADD"]["componentDefinition"]["componentsData"][0])
# While a layer is there, the frame around the turned row of Q-Links would lie across its keys: an empty part hides it.
parts.append({"key": "noFrame", "value": {"version": 4, "actions": [], "backgroundData": {"version": 1, "focussed": {"version": 1, "colour": "0", "image": ""}, "unfocussed": {"version": 1, "colour": "0", "image": ""}},
                                          "ignoreMousePresses": True, "disableCoarseDataWheel": False, "repeats": 1, "hideQLinkBounds": True, "componentsData": []}})
for name, layer, image, switch, words in (("AUTO", "ADD", "panel_add.png", "kAuAdd", None), ("SONG", "RENAME", "panel_name.png", "kNameOpen", "kPatNameText"), ("BEATS", "RENAME", "panel_name.png", "kNameOpen", "kBtNameText"),
                                          ("GROOVE", "RENAME", "panel_name.png", "kNameOpen", "kGrNameText"), ("RECORD", "NAME", "panel_name.png", "kNameOpen", "kNameText"), ("TRACKS", "NAME", "panel_name.png", "kTrNameOpen", "kTrNameText"), ("TRACKS 2", "NAME", "panel_name.png", "kTrNameOpen", "kTrNameText"),
                                          ("Q-LINKS", "LAYOUT", "panel_layout.png", "kLayOpen", "kLayText"), ("Q-LINKS 2", "LAYOUT", "panel_layout.png", "kLayOpen", "kLayText2")):
    back = copy(plate)
    back["componentData"].update(name="panel of " + layer)
    back["componentData"]["data"].update(image=image, imageType="Regular")
    back["bounds"]["bounds"] = "0 0 1280 628"
    page = by[name]["componentDefinition"]
    hide = entry("no frame", "noFrame", {"version": 1, "handleName": "Data"}, P[switch], (0, 0, 2, 2))
    top = [back, hide] + copy(by[layer]["componentDefinition"]["componentsData"])
    first_words = {"RENAME": P["kPatNameText"], "LAYOUT": P["kLayText"], "NAME": P["kNameText"]}.get(layer)
    if words and first_words:   # each page has its own text, so that Steg knows which one is there
        for c in top:
            if c["handle remapping"]["map"] and c["handle remapping"]["map"][0]["value"] == "Parameter %d" % first_words:
                c["handle remapping"]["map"][0]["value"] = "Parameter %d" % P[words]
                c["componentData"]["name"] = "text %d" % P[words]
    for c in top if switch == "kTrNameOpen" else ():   # its DONE
        if c["componentData"]["name"] == "touch %d 0" % P["kNameOpen"]:
            c["componentData"]["name"] = "touch %d 0" % P[switch]
            c["handle remapping"]["map"] = [{"key": "Data", "value": "Parameter %d" % P[switch]}]
    for side, there in ((0, page["componentsData"]), (1, top)):
        for c in there:
            c["bounds"]["version"] = 2
            c["bounds"].setdefault("additionalInvalidatingHandles", []).append("IndexedEnabling/%d/2/Parameter %d" % (side, P[switch]))
    page["componentsData"] = page["componentsData"] + top
for name in LAYERS:
    pages.remove(by[name])
pages.sort(key=lambda p: (p["fnKeyIndex"], p["fnKeySubIndex"]))
# What has the accent colour is there once for each of them, and only the one of the chosen accent is seen.
def accents(there):
    out = []
    for c in there:
        data = c["componentData"]["data"]
        field = next((f for f in ("image", "filmStrip") if os.path.exists(os.path.join(HERE, "assets", str(data.get(f))[:-4] + "@1.png"))), None)
        if not field and data.get("textStyle", {}).get("colour") != ACCENT_TEXT[0]:
            out.append(c)
            continue
        for n in range(ACCENTS):
            e = copy(c)
            if field and n:
                e["componentData"]["data"][field] = data[field][:-4] + "@%d.png" % n
                shutil.copy(os.path.join(HERE, "assets", e["componentData"]["data"][field]), OUT)
            elif not field:
                e["componentData"]["data"]["textStyle"]["colour"] = ACCENT_TEXT[n]
            e["bounds"]["version"] = 2
            e["bounds"].setdefault("additionalInvalidatingHandles", []).append("IndexedEnabling/%d/%d/Parameter %d" % (n, ACCENTS, P["kAccent"]))
            out.append(e)
    there[:] = out
for there in [page["componentDefinition"]["componentsData"] for page in pages] + [d["value"]["componentsData"] for d in parts]:
    accents(there)
json.dump(tui, open(path, "w"), indent=1)

# TRACKS and Q-LINKS have two layers of slots, SOUNDS, M GROUPS and LAYOUT the first one.
path = os.path.join(OUT, "Q-Links.json")
q = json.load(open(path))
layers = [{"Q-Link %d" % (i + 1): SLOTS[16 * n + i] for i in range(16)} for n in (0, 1)]
bars = {"Q-Link %d" % (i + 1): (P["kPartBars"], P["kPartSwing"])[i] if i < 2 else -1 for i in range(16)}   # SONG: how long the chosen part plays
movers = {"Q-Link %d" % (i + 1): P[("kLfoWave", "kLfoSpeed", "kLfoRestart", "kLfoPhase", "kModLfo", "kModTrack", "kModGoal", "kModDepth", "kModOffset")[i]] if i < 9 else -1 for i in range(16)}
setup = {"Q-Link %d" % (i + 1): P[("kVolume", "kRestart")[i]] if i < 2 else -1 for i in range(16)}
rec = {"Q-Link %d" % (i + 1): P[(RECS + ("kRecInput", "kRecBegin"))[i]] if i < 8 else -1 for i in range(16)}
takes = {"Q-Link %d" % (i + 1): P[("kLiveRepeat", "kLiveGrid", "kLiveLoud")[i]] if i < 3 else -1 for i in range(16)}   # LIVE
groove = {name: {"Q-Link %d" % (i + 1): P[k] + i for i in range(16)} for name, k in (("GROOVE", "kGrKnob1"),)}
groove.update({name: {"Q-Link %d" % (i + 1): P["kAuKnob1"] + i for i in range(16)} for name in ("AUTO", "ADD")})
groove.update({"MIXER": {"Q-Link %d" % (i + 1): P["kMxVol1"] + i for i in range(16)}, "MIXER 2": {"Q-Link %d" % (i + 1): P["kMxSend1"] + i for i in range(16)},
               "PUNCH": {"Q-Link %d" % (i + 1): P[PUNCHES[i]] if i < 12 else -1 for i in range(16)}, "COMP": {"Q-Link %d" % (i + 1): P[COMPS[i]] if i < 10 else -1 for i in range(16)}})
q["Screen Mode Q-Links"]["map"] = [{"Tab": key + 1, "SubTab": sub + 1, "Bank Direction": "Row", "Q-Links": dict(groove[name] if name in groove else setup if name == "SETUP" else rec if name == "RECORD" else bars if name == "SONG" else takes if name == "LIVE" else movers if name == "LFO" else layers[1 if name in ("TRACKS 2", "Q-LINKS 2") else 0])}
                                   for name, (key, sub) in where.items()]
q["Program Mode Q-Links"] = dict(layers[0])
json.dump(q, open(path, "w"), indent=1)

# MPCs with four Q-Links (Live, One, Key): the lights under the button Q-LINK run from the top to the bottom, the first one is Q-Links 1 to 4.
# So there the page Q-LINKS has these four in its top row, where MPCs with 4 x 4 knobs have them at the bottom (#4). See Akai's hardware-variants.md.
knobs = [(page, [c for c in page["componentDefinition"]["componentsData"] if c["componentData"]["type"] == "slotKnob"]) for page in pages]
knobs = [k for k in knobs if k[1]]   # found by their knobs, whatever the pages are called and wherever they are
assert len(knobs) == 2 and all(len(found) == 16 for _, found in knobs)
for page, found in knobs:
    page["qlinkBoundsData"] = page["qlinkBoundsData"][::-1]
    for c in found:
        x, y, w, h = map(int, c["bounds"]["bounds"].split())
        c["bounds"]["bounds"] = "%d %d %d %d" % (x, 75 + 492 - y, w, h)
# On a Live, the orange frame around the four turned Q-Links stays over LAYOUT, whatever hideQLinkBounds says: tried in a small part (1.3) and
# in one as large as the page (1.3.1, GitHub #4). So here LAYOUT is arranged for the frame: a row for each bank, at the left its four places, at
# the right eight parameters. The frame lies in the gaps, and shows the places that the knobs turn now.
ROWS = [62 + 139 * i for i in range(4)]
pick_at = {(a["x"], a["y"]): (645 + 155 * (i % 4), ROWS[i // 8] + 3 + 62 * (i % 8 // 4)) for i, a in enumerate(a for a in picks if a["image"].startswith("pick"))}
def moved(x, y, w, h, image, kind):   # a part of LAYOUT: its new place
    if (x, y) in pick_at:
        return pick_at[x, y] + (w, h), image
    if y >= 558:   # the three keys at the bottom
        return (327 + 156 * ((x - 17) // 418), 6 if kind != "Button" else 2, 150, 54 if kind != "Button" else 62), image.replace("laysave", "laysave_s").replace("layload", "layload_s").replace("layfactory", "layfactory_s")
    if 74 <= y < 256:   # the 16 places
        col, row = (x - 17) // 157, (y - 74) // 90
        n = row * 8 + col
        return (21 + 154 * (n % 4) + x - 17 - 157 * col, ROWS[n // 4] + 21 + y - 74 - 90 * row, w, h), image
    return (x, y, w, h), image
done = 0
for page in pages:
    top = page["componentDefinition"]["componentsData"]
    words = [c for c in top if c["componentData"]["name"] in ("text %d" % P["kLayText"], "text %d" % P["kLayText2"])]
    if not words:
        continue
    on = words[0]["bounds"]["additionalInvalidatingHandles"][0]
    assert on == "IndexedEnabling/1/2/Parameter %d" % P["kLayOpen"]
    for c in [c for c in top if on in c["bounds"].get("additionalInvalidatingHandles", [])]:
        data, kind = c["componentData"]["data"], c["componentData"]["type"]
        x, y, w, h = map(int, c["bounds"]["bounds"].split())
        if kind == "noFrame":
            top.remove(c)
        elif w == 1280:
            continue
        elif c in words:
            c["bounds"]["bounds"] = "23 14 300 38"
            data["textStyle"]["font"]["height"] = 22.0
        elif data.get("text", "").startswith("Turn a Q-Link"):
            c["bounds"]["bounds"] = "23 606 1230 22"
            data["textStyle"]["font"]["height"] = 18.0
            data["text"] = "Turn a Q-Link or tap its place at the left. Then tap the parameter it should turn."
        else:
            field = next((f for f in ("image", "filmStrip") if data.get(f)), None)
            to, image = moved(x, y, w, h, data[field] if field else "", kind)
            c["bounds"]["bounds"] = "%d %d %d %d" % to
            if field and image != data[field]:
                data[field] = image
                shutil.copy(os.path.join(HERE, "assets", image), OUT)
            done += 1
assert done >= 2 * (16 * 4 + 31 * 2 + 6 + 6)
json.dump(tui, open(os.path.join(OUT, "TUI - 1by4.json"), "w"), indent=1)

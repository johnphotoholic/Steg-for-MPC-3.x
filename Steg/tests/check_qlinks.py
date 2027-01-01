"""Checks the Q-Links of all pages for MPCs with 4 knobs, 4 x 4 knobs and rows of 8 or 16: the frame that the MPC draws around a bank
must hold exactly the controls that this bank turns. usage: check_qlinks.py TUI.json Q-Links.json [-v]"""
import json, re, sys

tui, ql = (json.load(open(p)) for p in sys.argv[1:3])
ORDER = {"Row": [[1, 2, 3, 4], [5, 6, 7, 8], [9, 10, 11, 12], [13, 14, 15, 16]], "RowTopDown": [[13, 14, 15, 16], [9, 10, 11, 12], [5, 6, 7, 8], [1, 2, 3, 4]],
         "Column": [[13, 9, 5, 1], [14, 10, 6, 2], [15, 11, 7, 3], [16, 12, 8, 4]], "ColumnBottomUp": [[1, 5, 9, 13], [2, 6, 10, 14], [3, 7, 11, 15], [4, 8, 12, 16]]}
KNOWN = {("RECORD", 2): 2}   # Input and Starts are keys below the knobs, outside the frame of Stretch and Gain
box = lambda b: [float(v) for v in (b.split() if isinstance(b, str) else b)]
pages = tui["pageData"]
pages = next(v for k, v in pages.items() if isinstance(v, list) and v and "tabName" in v[0]) if not isinstance(pages, list) else pages
# [Tab, SubTab] are numbered by the function keys
maps = {(m["Tab"] - 1, m["SubTab"] - 1): m for m in ql["Screen Mode Q-Links"]["map"]}
bad = 0
def fail(text):
    global bad; bad += 1; print("Q-LINK PROBLEM", text)
for p in pages:
    name, m = p["tabName"], maps.pop((p["fnKeyIndex"], p["fnKeySubIndex"]), None)
    if m is None: fail(name + ": no map"); continue
    where = {}
    for c in p["componentDefinition"]["componentsData"]:
        b = c["bounds"]["bounds"] if isinstance(c["bounds"], dict) and "bounds" in c["bounds"] else c["bounds"]
        if isinstance(b, dict): b = next(v for v in b.values() if isinstance(v, str) and len(v.split()) == 4)
        x, y, w, h = box(b)
        for q in c["handle remapping"]["map"] if isinstance(c.get("handle remapping"), dict) else []:
            n = re.fullmatch(r"Parameter (\d+)", str(q["value"]))
            if n and q["key"] == "Data": where.setdefault(int(n[1]), []).append((x, y, w, h))
    rects = [box(r) for r in p["qlinkBoundsData"]]
    for i, bank in enumerate(ORDER[m["Bank Direction"]]):
        params = [m["Q-Links"]["Q-Link %d" % q] for q in bank]
        used = [v for v in params if v >= 0]
        seen = [v for v in used if v in where]
        if "-v" in sys.argv: print("%-10s bank %d: Q-Links %s, %d used, %d on the page, frame %s" % (name, i + 1, bank, len(used), len(seen), rects[i] if i < len(rects) else "-"))
        if not rects: continue   # a page without frames
        if seen and i >= len(rects): fail("%s bank %d has no frame" % (name, i + 1)); continue
        if i >= len(rects): continue
        x, y, w, h = rects[i]
        inside = lambda b: x - 1 <= b[0] + b[2] / 2 <= x + w + 1 and y - 1 <= b[1] + b[3] / 2 <= y + h + 1
        if sum(not any(inside(b) for b in where.get(v, [])) for v in used) == KNOWN.get((name, i + 1), 0): used_out = []
        else: used_out = used
        for v in used_out:
            if v not in where: fail("%s bank %d: parameter %d isn't on the page" % (name, i + 1, v))
            elif not any(inside(b) for b in where[v]): fail("%s bank %d: parameter %d is outside the frame" % (name, i + 1, v))
        for v in [n for n in m["Q-Links"].values() if n >= 0 and n not in used]:
            if any(inside(b) for b in where.get(v, [])): fail("%s bank %d: the frame also holds parameter %d of another bank" % (name, i + 1, v))
# What Q-Links 1 and 2 must turn on each page, by name, whatever the order of the tabs. With params.json as a third file.
if len(sys.argv) > 3 and sys.argv[3].endswith("params.json"):
    names = [q["name"] for q in json.load(open(sys.argv[3]))["params"]]
    WANT = {"LIVE": ("Note Repeat", "Quantize"), "SONG/GRV": ("Part Bars", "Part Swing"), "GROOVE": ("Groove 1", "Groove 2"),
            "RECORD": ("Start", "End"), "LFO/AUTO": ("Shape", "Speed"), "AUTO": ("Auto Step 1", "Auto Step 2"), "MIX/FX": ("Mix Volume 1", "Mix Volume 2"), "MIXER 2": ("Punch Level 1", "Punch Level 2"),
            "PUNCH": ("Punch Attack", "Punch Sustain"), "COMP": ("Comp Threshold", "Comp Ratio"), "SETUP": ("Master", "Restart")}
    by = {(m["Tab"] - 1, m["SubTab"] - 1): m["Q-Links"] for m in ql["Screen Mode Q-Links"]["map"]}
    layers = {n: [by[next((p["fnKeyIndex"], p["fnKeySubIndex"]) for p in pages if p["tabName"] == n)]["Q-Link %d" % q] for q in (1, 2)] for n in ("TRACKS", "TRACKS 2")}
    for p in pages:
        name, turns = p["tabName"], by[(p["fnKeyIndex"], p["fnKeySubIndex"])]
        have = [turns["Q-Link 1"], turns["Q-Link 2"]]
        if name in WANT: good = tuple(names[v] for v in have) == WANT[name]
        else: good = have == layers["TRACKS 2" if name in ("TRACKS 2", "Q-LINK 2") else "TRACKS"]
        if not good: fail("%s: Q-Links 1 and 2 turn %s" % (name, [names[v] for v in have]))
# The MPC saves with a project what the Q-Links turn in each place (button, page), so a page must never move and a place never change after
# 1.3, or older projects get wrong Q-Links. New pages go behind the last page of a button. places-1.3.json is how it was on the day of 1.3:
# check_qlinks.py TUI.json Q-Links.json params.json --freeze writes it, only before that release.
import os
kept = os.path.join(os.path.dirname(os.path.abspath(__file__)), "places-1.3.json")
names = {(p["fnKeyIndex"] + 1, p["fnKeySubIndex"] + 1): p["tabName"] for p in pages}
places = [{"Tab": m["Tab"], "SubTab": m["SubTab"], "Page": names.get((m["Tab"], m["SubTab"])), "Q-Links": [m["Q-Links"]["Q-Link %d" % i] for i in range(1, 17)]} for m in ql["Screen Mode Q-Links"]["map"]]
if "--freeze" in sys.argv:
    open(kept, "w").write("[\n" + ",\n".join(json.dumps(p) for p in places) + "\n]\n")
for p in json.load(open(kept)):
    if p not in places: fail("button %d, page %d is not as in 1.3: %s. Older projects would get wrong Q-Links" % (p["Tab"], p["SubTab"], p["Page"]))
if maps: fail("maps without a page: %s" % list(maps))
print("Q-Links: %d problems" % bad)
sys.exit(bad > 0)

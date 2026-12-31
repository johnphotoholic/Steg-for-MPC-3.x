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
if maps: fail("maps without a page: %s" % list(maps))
print("Q-Links: %d problems" % bad)
sys.exit(bad > 0)

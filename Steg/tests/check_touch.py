"""Looks at every page as the finger does: check_touch.py TUI.json ui.json
1. two touch areas on top of each other, 2. a text or picture that lies over a touch area, 3. a key in the picture without a touch area,
4. a part, such as the frame of the focus, that is larger than what it lies in: the MPC cuts it off."""
import json, re, sys
tui, ui = json.load(open(sys.argv[1])), json.load(open(sys.argv[2]))
def find(o, key):
    if isinstance(o, dict):
        if key in o: yield o
        for v in o.values(): yield from find(v, key)
    elif isinstance(o, list):
        for v in o: yield from find(v, key)
kinds, cut = {}, set()
for o in find(tui, "key"):
    if isinstance(o.get("value"), dict) and "componentsData" in o["value"]: kinds[o["key"]] = o["value"]
rect = lambda c: [float(v) for v in c["bounds"]["bounds"].split()]
def flat(c, dx=0, dy=0, sides=()):   # every part with its place on the page
    x, y, w, h = rect(c)
    x, y = x + dx, y + dy
    sides = sides + tuple(m.group(1, 2) for v in c["bounds"].get("additionalInvalidatingHandles", []) for m in [re.match(r"IndexedEnabling/(\d+)/\d+/(.+)", v)] if m)
    d = c["componentData"]
    when = c["bounds"].get("whenVisible", "Always")
    if d["type"] in kinds and d["type"] not in ("Button", "Label", "Image"):
        inner = kinds[d["type"]]["componentsData"]
        yield {"name": d["name"], "type": "own", "at": (x, y, w, h), "sides": sides, "when": when, "list": any(i["componentData"]["type"] == "Button" for i in inner)}
        for i in inner:
            a, b, c2, d2 = rect(i)
            if a < 0 or b < 0 or a + c2 > w or b + d2 > h: cut.add((d["name"], i["componentData"]["name"], i["bounds"]["bounds"], (w, h)))
            yield from flat(i, x, y, sides)
    else:
        yield {"name": d["name"], "type": d["type"], "at": (x, y, w, h), "sides": sides, "when": when}
def over(a, b, by=3):
    x, y = min(a[0] + a[2], b[0] + b[2]) - max(a[0], b[0]), min(a[1] + a[3], b[1] + b[3]) - max(a[1], b[1])
    return x > by and y > by
together = lambda a, b: not any(p == q and i != j for i, p in a["sides"] for j, q in b["sides"])
bad = 0
KNOWN = (r'\bseg \d', r'^SETUP .*Restart', r'^TRACKS NO TOUCH AREA (bars|speed|swing|mix)\.png', r'NO TOUCH AREA mx_state')   # choices made of keys, wide empty edges, plates that only show something
def say(*a):
    global bad
    if any(re.search(k, " ".join(map(str, a))) for k in KNOWN): return
    bad += 1; print(*a)
for page in find(tui, "tabName"):
    name, tops = page["tabName"], page["componentDefinition"]["componentsData"]
    groups = [list(flat(c)) for c in tops]
    for c in sorted(cut): say(name, "CUT OFF", *c)
    cut.clear()
    for g in groups:
        for a in g:
            if a["at"][0] < 0 or a["at"][1] < 0 or a["at"][0] + a["at"][2] > 1280 or a["at"][1] + a["at"][3] > 628: say(name, "OUTSIDE", a["name"], a["at"])
    takes = lambda g: [p for p in g if p["type"] == "Button"] or [p for p in g[:1] if p["type"] == "own"]
    for i, g in enumerate(groups):
        for a in takes(g):
            for h in groups[i + 1:]:
                for b in takes(h):
                    if together(a, b) and over(a["at"], b["at"]): say(name, "TWO TOUCH AREAS", a["name"], a["at"], b["name"], b["at"])
                if not takes(h):
                    for b in h:
                        if together(a, b) and over(a["at"], b["at"]): say(name, "COVERED", a["name"], a["at"], "by", b["type"], b["name"], b["at"])
        t = takes(g)
        for k, a in enumerate(t):
            for b in t[k + 1:]:
                if over(a["at"], b["at"]): say(name, "TWO IN A LIST", a["name"], a["at"], b["name"], b["at"])
    if len(sys.argv) > 3: continue
    for p in ui["pages"]:
        if p["name"].replace("LFO", "LFO/AUTO") != name and p["name"] != name and not (name == "AUTO" and p["name"] == "ADD"): continue
        for a in p.get("art", []):
            if a["w"] < 44 or a["h"] < 40 or a["h"] > 110 or a["w"] > 420: continue
            m = (a["x"] + a["w"] / 2 - 1, a["y"] + a["h"] / 2 - 1, 2, 2)
            if not any(over(t["at"], m, 0) for g in groups for t in takes(g)): say(p["name"], "NO TOUCH AREA", a["image"], (a["x"], a["y"], a["w"], a["h"]))
print("touch areas: %d problems" % bad)
sys.exit(bad > 0)

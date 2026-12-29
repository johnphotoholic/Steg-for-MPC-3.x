"""Adds the status line to the generated page. Usage: delete skins/, build, run this script, build again."""
import json, os, shutil

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "skins")
shutil.rmtree(OUT, ignore_errors=True)
shutil.copytree(os.path.join(HERE, "build", "yourmind music - VST - Steg Send", "Plugin Skins"), OUT)
path = os.path.join(OUT, "TUI.json")
tui = json.load(open(path))
page = tui["pageData"]["tabs"][0]["componentDefinition"]["componentsData"]
for text, param, y, size in ((None, 2, 240, 36), ("SEND: plays this send of Steg here. One Steg Send for each send you use.", 0, 300, 27),
                             ("RECORD: hands the sound of this track to the page RECORD in Steg.", 0, 342, 27),
                             ("To record an input: put it on an audio track with this input and Monitor In.", 0, 384, 27),
                             ("Monitor OFF: you don't hear this track while it is on RECORD, but Steg does.", 0, 426, 27)):
    data = {"version": 1, "textStyle": {"version": 1, "font": {"version": 1, "name": "Titillium Web", "style": "SemiBold", "height": float(size)},
            "colour": "ffffffff" if text is None else "ffa0a0a6", "justification": "left verticallyCentred", "case": "Original"},
            "type": "Text" if text else "Value", "handleName": "Data"}
    if text:
        data["text"] = text
    page.append({"version": 2, "componentData": {"version": 1, "name": text or "status", "type": "Label", "data": data},
                 "handle remapping": {"version": 1, "map": [{"key": "Data", "value": "Parameter %d" % param}]},
                 "bounds": {"version": 1, "acceptsHWFocus": "No", "showWhenDataModelInvalid": "Show", "whenVisible": "Always",
                            "boundsType": "Absolute", "bounds": "23 %d 1200 50" % y}})
json.dump(tui, open(path, "w"), indent=1)

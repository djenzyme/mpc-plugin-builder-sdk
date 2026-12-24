#!/usr/bin/env python3
"""Writes ui.json: three pages, and where each cow stands on them. Run after moving a cow, then build."""
import json, os
HERE = os.path.dirname(os.path.abspath(__file__))
NAMES = ["Daisy", "Barry", "Hamish", "Clover", "Dot", "Mildred"]
def cow(name, who, cx, ground, scale):
    w, h = round(360 * scale), round(288 * scale)
    return {"image": "cow_%s.png" % name.lower(), "x": round(cx - w / 2), "y": round(ground - h), "w": w, "h": h,
            "param": "%s %s" % (who, name), "frames": 10}
def herd(places, solo):                      # back row first, so the cows in front overlap them
    return [cow(n, "Herd", *p) for n, p in places] + [cow(n, "Solo", *solo) for n in NAMES]
farm = herd([("Hamish", (372, 334, .60)), ("Clover", (716, 326, .56)),
             ("Barry", (172, 478, .94)), ("Daisy", (545, 480, .88)), ("Mildred", (1108, 480, .92)), ("Dot", (838, 482, .84))],
            (640, 484, 1.24))
low = herd([("Hamish", (350, 498, .62)), ("Clover", (742, 494, .60)),
            ("Barry", (170, 616, .86)), ("Daisy", (556, 618, .84)), ("Mildred", (1120, 618, .86)), ("Dot", (846, 620, .80))],
           (640, 622, .98))
def knob(p, **k): return dict({"param": p, "widget": "knob"}, **k)
def switch(p): return {"param": p, "widget": "switch"}
E = "empty"
ui = {"kit": {"theme": "mpc-red", "accent": "ffd4501f"}, "qlinkGroups": "rows",
      "style": {"background": "ff36221a", "accent": "ffd4501f", "text": "ffffffff", "muted": "ffe6cfae"},
      "pages": [
        {"name": "FARM", "background": "page_farm.png", "art": farm,
         "controls": [E] * 12 + [switch("Cows"), knob("Soloist", overlay="menu", visibleWhen={"param": "Cows", "choice": "Solo"}), knob("Valley"), {"param": "Volume", "widget": "fader"}]},
        {"name": "MOO", "background": "page_moo.png", "art": low,
         "controls": [knob("Size", polarity="bipolar"), knob("Mouth"), knob("Growl"), knob("Breath"),
                      knob("Mmm"), knob("Swoop"), knob("Wobble"), knob("Tail")]},
        {"name": "PLAY", "background": "page_play.png", "art": low,
         "controls": [switch("Play"), knob("Length"), knob("Glide"), knob("Tune", polarity="bipolar"),
                      switch("Cast"), knob("Stray"), knob("Spread"), knob("Touch")]}]}
json.dump(ui, open(os.path.join(HERE, "ui.json"), "w"), indent=1)

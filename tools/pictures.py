#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""docs/'s pictures, from the screens the test draws:  ./test.sh DIR && tools/pictures.py DIR"""
import pathlib, sys
from PIL import Image
D, O = pathlib.Path(sys.argv[1]), pathlib.Path(__file__).resolve().parent.parent / "docs"
g = lambda n: Image.open(D / (n + ".ppm")).convert("RGB")
def put(im, name): im.convert("P", palette=Image.ADAPTIVE, colors=128).save(O / name, optimize=True)
put(g("splash").resize((720, 720), 0), "card.png")       # the Hub's card: square, 240..1024
for n, s in {"rack": "card", "sound303": "sound303", "wave": "wave", "song": "song-loop", "graph": "graph", "prog303": "prog-pitch", "mixer": "mixer"}.items():
    put(g(s).resize((480, 480), 0), n + ".png")
im = Image.new("RGB", (1340, 540), (13, 17, 20))
im.paste(g("splash").resize((480, 480), 0), (30, 30))
for i, n in enumerate(("card", "sound303", "wave", "song-loop", "mixer", "graph")): im.paste(g(n), (550 + i % 3 * 260, 20 + i // 3 * 260))
put(im, "banner.png")

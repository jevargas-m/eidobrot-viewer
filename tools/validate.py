#!/usr/bin/env python3
"""Is this image really that fractal? Draws a recipe with the viewer and compares it with a published image.

    python3 tools/validate.py recipe.json image.png
    python3 tools/validate.py a.json a.png b.json b.webp --sheets checked/

It checks three things: the recipe's code, computed without the viewer; that the viewer can draw it; and that the figure is the same.
Two correct drawings are never identical: orbits are chosen at random, and size, framing, compression and numeric precision add small
differences. So the question is only whether the figure changed. Both images are compared at 256 px:

    SAME       0.95 or more       the same figure
    LOOK       from 0.85 to 0.95  usually the same, with other tones or grain: open the sheet and decide
    DIFFERENT  less than 0.85     almost always another figure; an image with heavy grain can also land here, so look at it

Returns 0 if all are SAME, 2 if some must be looked at, 1 if any is DIFFERENT or could not be checked. Needs NumPy and Pillow."""
import argparse
import json
import os
import subprocess
import sys
import tempfile

import numpy as np
from PIL import Image

import recipe_code

SAME, LOOK, SIDE, SIZE = .95, .85, 256, 512


def open_flat(path, background=None):
    """An image without transparency. Only an `orbit-regions` recipe says what goes behind it: its background."""
    i = Image.open(path)
    if background:
        under = Image.new("RGBA", i.size, tuple(round(255 * min(1, max(0, v))) for v in background) + (255,))
        return Image.alpha_composite(under, i.convert("RGBA")).convert("RGB")
    if "A" in i.convert("RGBA" if "transparency" in i.info else i.mode).getbands() and i.convert("RGBA").getextrema()[3][0] < 255:
        raise ValueError("the image has transparent parts; put it on its background first")
    return i.convert("RGB")


def alike(a, b, side=SIDE):
    """Pearson correlation of all color values, with both images reduced to the same small size."""
    if abs(a.width / a.height - b.width / b.height) > .02 * a.width / a.height:
        raise ValueError("the image does not have the recipe's proportions")
    k = side / max(a.size)
    size = max(1, round(a.width * k)), max(1, round(a.height * k))
    x, y = (np.asarray(i.resize(size, Image.LANCZOS), float).ravel() for i in (a, b))
    if not x.std() or not y.std():
        raise ValueError("one of the images is a single flat color")
    return float(np.corrcoef(x, y)[0, 1])


def verdict(r):
    return "SAME" if r >= SAME else "LOOK" if r >= LOOK else "DIFFERENT"


def draw(viewer, recipe, folder, size, quality):
    photo = os.path.join(folder, "drawn.png")
    p = subprocess.run([viewer, recipe, "--size", str(size), "--quality", str(quality), "--save", photo], capture_output=True, text=True)
    if p.returncode:
        raise ValueError("the viewer rejects it: " + (p.stderr or p.stdout).strip())
    return open_flat(photo)


def check(recipe, image, o):
    """-> code, correlation"""
    with open(recipe, encoding="utf8") as f:
        j = json.load(f)
    code, stated = recipe_code.code(j["recipe"]), j.get("metadata", {}).get("code")
    if stated not in (None, code):
        raise ValueError(f"the file says {stated}, but its numbers give {code}")
    render = j["recipe"].get("render")
    flat = isinstance(render, dict) and render.get("name") == "orbit-regions"
    theirs = open_flat(image, j["recipe"]["background"] if flat else None)
    with tempfile.TemporaryDirectory() as folder:
        ours = draw(o.viewer, recipe, folder, o.size or SIZE, o.quality)
        r = alike(ours, theirs)
        if r < SAME and not o.size:                                   # fine detail is lost in a small drawing: look again, larger
            larger = draw(o.viewer, recipe, folder, SIZE * 2, o.quality)
            if alike(larger, theirs) > r:                             # not always better: a very close framing also gains grain
                ours, r = larger, alike(larger, theirs)
    if o.sheets:                                                      # the published image on the left, the viewer's on the right
        os.makedirs(o.sheets, exist_ok=True)
        sheet = Image.new("RGB", (ours.width * 2 + 8, ours.height), "white")
        sheet.paste(theirs.resize(ours.size, Image.LANCZOS), (0, 0))
        sheet.paste(ours, (ours.width + 8, 0))
        sheet.save(os.path.join(o.sheets, code + ".png"))
    return code, r


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("files", nargs="+", metavar="RECIPE IMAGE", help="one or more pairs")
    a.add_argument("--viewer", default="build/viewer-min", help="the viewer to draw with (build/viewer-min)")
    a.add_argument("--size", type=int, help="longest side to draw, in pixels (512, and 1024 if that is not enough)")
    a.add_argument("--quality", type=int, default=20, help="orbits per pixel (20)")
    a.add_argument("--sheets", metavar="FOLDER", help="save both images side by side, published on the left")
    o = a.parse_args()
    if len(o.files) % 2:
        a.error("give each recipe followed by its image")
    seen = set()
    for recipe, image in zip(o.files[::2], o.files[1::2]):
        try:
            code, r = check(recipe, image, o)
            v = verdict(r)
            print(f"{v:<9}  {r:.3f}  {code}  {image}", flush=True)
        except (ValueError, KeyError, TypeError, OSError) as e:
            v = "FAILED"
            print(f"{v:<9}  -      {recipe}: {e}", flush=True)
        seen.add(v)
    return 1 if seen & {"DIFFERENT", "FAILED"} else 2 if "LOOK" in seen else 0


if __name__ == "__main__":
    sys.exit(main())

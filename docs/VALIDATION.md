# Validating a rendering

A recipe is a claim: *these numbers give this figure*. This document is about checking that claim, with this viewer or with a renderer of
your own, and about where rendering can get better.

## What must match

The figure. Two drawings of a recipe are never identical: zoom, framing, size, screen, numeric precision and the random choice of orbits all
leave small differences. If something clearly different comes out, the recipe does not validate that image.

## Check ours

**The code.** Two separate programs, one in C++ and one in Python, compute it from the same text:

```bash
viewer-min examples/virgen.json --info
python3 tools/recipe_code.py examples/virgen.json
python3 tools/recipe_code.py --vectors spec/test-vectors.json
```

**The figure.** Draw a recipe and compare it with the photo it came with, or with another renderer's version:

```bash
viewer-min examples/classic.json --size 512 --save mine.png
python3 tools/compare.py mine.png theirs.png          # needs NumPy and Pillow
```

It prints a correlation, where 1 is identical. Two correct renderings never match pixel by pixel, because orbits are chosen at random, so
compare at 300 to 500 px, where grain weighs little, and **look at both images too**: a number does not see a missing halo.

## Check yours

A renderer in any language can say it draws `fractal-recipe/2` if it:

1. gets the code of every recipe in [`spec/test-vectors.json`](../spec/test-vectors.json), in its shared spelling;
2. accepts and rejects the formulas listed there;
3. rejects an unknown field inside `recipe`, a wrong `code` and a newer version;
4. draws the recipes in [`examples/`](../examples) as the same figures as this viewer. As a guide, the results below;
5. says so when there is something it does not draw.

## What has been measured

| Comparison | Correlation |
|---|---|
| This viewer against the Eidobrot engine, six photos at 300 to 500 px | 0.989 to 0.995 in five; 0.90 to 0.93 in the sixth, a very close framing full of fine dots |
| GPU against CPU in this viewer, `classic.json` at 2048 px, NVIDIA RTX 5070 Laptop | 0.999 |
| The same, with Metal on an Apple M6 | 0.999 |

The default method and the two options, over 60 recipes from the gallery at 256 px on the CPU, against the engine's preview. The previews were an
imitation of the engine's in C++, checked against one real preview: 0.998.

| Method | Median correlation | Recipes below 0.95 |
|---|---|---|
| `recipe`, the default | 0.991 | 3 of 60 |
| `exact` | 0.975 | 13 of 60 |
| `fast`, which was the only one before | 0.975 | 21 of 60 |

Speed was measured with what is now the fast track. On that laptop, for `classic.json` at 2048 px: 4 to 6 s on the GPU and 49 s on the CPU's 32 threads. On an Apple M6, with Metal: 9 s on the GPU and 21 s on the CPU's 12 threads.

**Not measured yet:** all six photos were `z^2 + c`, so Tricorn, Celtic, multibrots and Julia variants have not been compared with the engine.
The six photos are not in this repository.

## Better ways to render

The recipe fixes the figure. How to get there faster, cleaner or larger is open. What we know falls short:

- **Close framings.** The sixth photo above. Fine dots are where grain removal and detail compete.
- **Sampling.** The short `metropolis` chains leave a mark that recipes depend on ([specification, section 8](../spec/SPECIFICATION.md#8-how-it-is-painted)), so by default the viewer repeats them.
  Is there a deterministic or cheaper way to get the same mark?
- **Long orbits.** Ranges of 1000 steps and up are slow, and on the GPU they make invocations wait for each other.
- **Grain.** Two independent halves tell noise from detail at five scales, in `remove_grain`. There may be better estimators.
- **Precision.** The GPU uses single precision, which limits how far a frame can zoom.
- **Large photos.** 24 megapixels take about 200 MB per step range. Tiling would lift the limit.
- **Other renders:** `anti-buddhabrot`, `escape-time`, `distance-estimate` and the rest have a [reserved name](../spec/MANIFESTO.md#renders) and no code.

If you try one, publish the recipe, both images, the correlation, the time and the hardware. A result that did not work is useful too.

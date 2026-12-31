#!/usr/bin/env python3
"""How alike are two renderings of the same recipe?

    python3 tools/compare.py mine.png theirs.png

Two correct renderings never match pixel by pixel, because orbits are chosen at random. What must match is the figure, so this prints
the Pearson correlation of all color values (1 is identical) and the mean absolute difference, from 0 to 255. The second image is
resized to the first one's size. Needs NumPy and Pillow."""
import sys

import numpy as np
from PIL import Image


def main(a, b):
    a, b = Image.open(a).convert("RGB"), Image.open(b).convert("RGB")
    if abs(a.width / a.height - b.width / b.height) > 0.02:
        sys.exit("the two images have different proportions")
    if a.size != b.size:
        b = b.resize(a.size, Image.LANCZOS)
    x, y = (np.asarray(i, float).ravel() for i in (a, b))
    print(f"correlation {np.corrcoef(x, y)[0, 1]:.4f}   mean difference {np.abs(x - y).mean():.2f} of 255   {a.width} x {a.height} px")


if __name__ == "__main__":
    main(*sys.argv[1:]) if len(sys.argv) == 3 else sys.exit(__doc__)

# Contributing

Thank you for looking. There are three things to work on here, and each has its own bar:

| You want to | Start with | What we ask |
|---|---|---|
| **Check a recipe** or our results | [docs/VALIDATION.md](docs/VALIDATION.md) | the recipe, both images and the numbers |
| **Render better,** or on another platform | [docs/PORTING.md](docs/PORTING.md) | same figure, shown with `tools/compare.py` |
| **Change the format** | [below](#changing-the-format) | an issue first; existing recipes keep their code |

Small fixes can go straight to a pull request. For anything larger, open an issue first so nobody works twice.

## Setting up

```bash
git clone https://github.com/jevargas-m/eidobrot-viewer.git
cd eidobrot-viewer
cmake -S . -B build -DVIEWER_GPU=OFF       # the quickest build: no downloads, no GPU
cmake --build build -j
ctest --test-dir build --output-on-failure
python3 tools/recipe_code.py --vectors spec/test-vectors.json
```

## Code

- **C++17, and no libraries in `core/`.** When in doubt between a feature and code that is easy to port, we pick the second.
- Follow the style of the file you are in: four spaces, short functions, comments that say why.
- Names and comments in English. The Spanish words in `core/recipe.cpp` are data: the
  [internal spelling](spec/SPECIFICATION.md#6-the-internal-spelling) that codes are computed from.
- It must build without warnings, and the tests must pass. New behavior comes with a test in `tests/tests.cpp`.
- **A recipe that cannot be drawn faithfully is rejected with a message,** never drawn differently in silence.

## Changes that affect the image

Say which recipes you drew, at what size, and what `tools/compare.py` gives before and after. Include both images. If the figure changes and not
only the grain, it is a change to the format and not to the viewer.

## Changing the format

Open an issue with the *Format proposal* template. A proposal must say:

1. what the field, formula or render means, precisely enough for another person to write it;
2. what its absence means, so that every existing recipe keeps its meaning **and its code**;
3. at least one program that draws it, even a prototype.

An accepted change updates the manifesto, the specification, the schema and the test vectors in the same pull request.

## Pull requests

One topic each, with a description of what changes and how you checked it. By taking part you agree to the [code of conduct](CODE_OF_CONDUCT.md).

Contributions are accepted under the license of the file they change: MIT for the code, CC BY 4.0 for the manifesto and the specification.

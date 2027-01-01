# fractal-recipe/2

**A small, open text file that says exactly which fractal an image is,** so that another person, with another program, on another
computer, can draw it again.

Version 2, 30 December 2026. This repository is its public home.

## Why

A fractal image is usually shared as pixels. The pixels do not say which formula made them, which region, which orbits, or how density
became color, so nobody else can check the image, print it larger or improve on it. When the settings are saved, they are often tied to one
program and die with it.

A recipe fixes that. It is:

- **Complete.** Everything that decides the figure is inside, and nothing is implied by a program's version.
- **Independent of the program.** It describes mathematics, not menus. Anyone can write a renderer for it, in any language.
- **Checkable.** Each recipe has a short code computed from its numbers. Same recipe, same code, everywhere.
- **Safe to open.** It is data. The formula is written in a closed language that is read, never executed.
- **Small.** A couple of kilobytes, whether the photo is a thumbnail or 24 megapixels.

That separation is the point: **the recipe says what to draw, and renderers compete on how well they draw it.**

## A recipe

One JSON per image. This one is complete: [the figure in the README](../README.md), named *Virgen*. It is also in
[`examples/virgen.json`](../examples/virgen.json).

```json
{
  "format": "fractal-recipe/2",
  "metadata": {"name": "Virgen", "author": "Eidobrot", "code": "eb-6jqma5xvcz"},
  "recipe": {
    "model": {"name": "mandelbrot", "formula": "z^2 + c", "julia": 0, "c": 0},
    "render": {"name": "buddhabrot"},
    "sampling": "metropolis",
    "view": [-1.55, 0.0, 1.2],
    "aspect": 0.621667,
    "frame": [-0.024295, -0.255481, 0.935745, 0.030862],
    "layers": [
      {"iterations": [5, 50], "black": 0.584, "span": 0.177, "gamma": 1.41, "color": [-0.33, -0.412, -0.307]},
      {"iterations": [7, 12], "black": 0.719, "span": 0.948, "gamma": 0.853, "color": [0.432, 0.405, 0.439]},
      {"iterations": [10, 100], "black": 0.734, "span": 0.597, "gamma": 1.454, "color": [0.209, 0.174, 0.213]},
      {"iterations": [6, 14], "black": 0.861, "span": 1.0, "gamma": 2.146, "color": [-0.179, -0.189, -0.182]},
      {"iterations": [5, 15], "black": 0.431, "span": 0.992, "gamma": 1.243, "color": [-0.477, -0.505, -0.49]},
      {"iterations": [5, 50], "black": 0.642, "span": 0.256, "gamma": 2.024, "color": [0.19, 0.185, 0.215]}
    ],
    "background": [0.909, 0.909, 0.847]
  }
}
```

## What it says, top to bottom

Three fields at the top and nothing else: `format`, `metadata` and `recipe`.

| Field | What it is |
|---|---|
| `format` | `fractal-recipe/2`. A reader rejects a version higher than the one it knows |
| `metadata` | **optional, and so is everything in it.** What travels with the recipe without changing the figure: `name`, `author`, `code`, and also `size`, `volume`, `provenance`, `made_with` and `notes`. Anything a reader does not know here, it keeps and ignores |
| `recipe` | **the only required field.** What makes the image that image |
| `recipe.model` | **what is iterated.** `formula` is one step of the iteration, written out; `name` is for people; `julia` and `c` are the variant |
| `recipe.render` | **what is drawn with that iteration.** `name` `buddhabrot`: where the escaping orbits pass. It is an object, like the model, so it can grow: `orbit-regions` carries its colors inside |
| `recipe.sampling` | how orbits are chosen: `metropolis` or `exact`. See the table below |
| `recipe.view` | `[re, im, width]`: the region of the plane that is computed |
| `recipe.aspect`, `recipe.frame` | width over height, and `[dx, dy, zoom, rotation]`: the crop inside the view |
| `recipe.layers` | the maps that are added together. Each one: `iterations`, the orbits that escape between those step counts; `black`, `span` and `gamma`, its contrast; `color`, what it adds or subtracts |
| `recipe.background` | the background colour |

## The model is written, not named

`formula` is a closed language: it describes, it does not program. Any program can read it without executing anything.

| `formula` | `name` |
|---|---|
| `z^2 + c` | mandelbrot |
| `z^3 + c` … `z^8 + c` | multibrot |
| `conj(z)^2 + c` | tricorn |
| `absre(z^2) + c` | celtic |

It only admits `z`, `c`, an integer power from 2 to 8, and `conj`, `abs`, `absre` and `absim`. The formula rules: `name` decides
nothing. With `julia` from 0 to 1 the same iteration goes from the Buddhabrot (0) to the Julia set of `c` (1).

## Renders

`render` says what is drawn with the model's iteration. These are the known ones and how each is written:

| How it is written | What it draws | In version 2 |
|---|---|---|
| `{"name": "buddhabrot"}` | where the orbits that **escape** pass. Each layer takes the orbits that escape within its `iterations` | yes |
| `{"name": "orbit-regions", "regions": [...]}` | each starting point with a flat color, by **how long its orbit lasts** or **which cycle it settles into**. It has no `layers` and no `sampling` | yes |
| `{"name": "anti-buddhabrot"}` | where the orbits that **never escape** pass | planned |
| `{"name": "escape-time"}` | each starting point, by how many steps it takes to escape. The classic Mandelbrot picture | planned |
| `{"name": "smooth-escape-time"}` | the same, without the bands between step counts | planned |
| `{"name": "distance-estimate"}` | each starting point, by how far it is from the boundary of the set | planned |
| `{"name": "orbit-trap"}` | each starting point, by how close its orbit comes to a given shape | planned |

A Nebulabrot needs no entry of its own: it is a `buddhabrot` with three layers, one per colour channel, each with its own
`iterations`. A reader rejects a `render` it cannot draw (rule 3). The planned ones are named here so that everyone uses the same
word when they arrive; today only `buddhabrot` and `orbit-regions` are accepted.

## Samplings

`sampling` is one word. These are the known ones:

| `sampling` | What it does | In version 2 |
|---|---|---|
| `metropolis` | Metropolis-Hastings chains that look for the orbits passing through the view. The usual one, and it leaves its mark on the figure | yes |
| `exact` | the same chains, seeded with their correct weight. Only for views narrower than 1 | yes |
| `uniform` | starting points drawn evenly at random over the whole plane. The classic Buddhabrot way | planned |
| `grid` | one point per pixel. The natural choice when drawing on the plane of starting points, as in escape time | planned |

The exact numbers of `metropolis` and `exact` (chains, steps and jump size) are in
[SPECIFICATION.md, section 8](SPECIFICATION.md#8-how-it-is-painted): they are part of the version.

## Five rules

1. **What is made stays valid forever.** Every saved recipe remains valid, with the same code.
2. **What is missing means the usual.** Every new field is optional.
3. **Place decides.** Inside `recipe` goes only what changes the figure, and whatever a reader does not understand there, it rejects.
   In `metadata`, it keeps it and ignores it.
4. **Describe, do not program.** Formulas and names from a registry; never code.
5. **Identity by numbers.** The code does not depend on the order, the spacing or the language of the fields.

## Versions

| Version | What it is |
|---|---|
| `fractal-recipe/2` | this one: in English, with everything in view, the model written as a formula, and `metadata` with name, author and code |
| `fractal-recipe/1` | the first days of the same spelling. Still read, no longer written |
| `receta-fractal/1` | the internal spelling of the Eidobrot engine: in Spanish, and without whatever has its usual value. Codes are computed from it |

They are spellings of the same thing and give **the same code**. A new renderer only needs to read `fractal-recipe/2`.

## What is left out, on purpose

This JSON represents **one fractal image**. Channel mixes, textures and finishes made by other programs are applications
built on top of it, and are not part of this version. Neither are other ways of drawing than the two above, nor other formulas
than the ones above: they come later, through rules 2 and 3, without breaking what exists.

## This is enough to draw the image

The recipe holds the figure; how it is painted, step by step and with its numbers, is in
[SPECIFICATION.md, section 8](SPECIFICATION.md#8-how-it-is-painted). The result is the same figure, not the same pixels, because orbits are
chosen at random. How to tell whether two renderings agree is in [VALIDATION.md](../docs/VALIDATION.md).

The viewer in this repository does it: it is a separate C++ implementation, not the engine that found the figures.

## How it changes

The format grows through issues and pull requests in this repository. A proposal says what it adds, what its absence means, and how
existing recipes keep their code. See [CONTRIBUTING.md](../CONTRIBUTING.md#changing-the-format).

## Where everything is

| What | Where |
|---|---|
| Every field, how the code is computed and how it is painted | [SPECIFICATION.md](SPECIFICATION.md) |
| JSON Schema | [`fractal-recipe.schema.json`](fractal-recipe.schema.json) |
| Test vectors, with both spellings and their code | [`test-vectors.json`](test-vectors.json) |
| Readers | [`core/recipe.cpp`](../core/recipe.cpp), in C++, and [`tools/recipe_code.py`](../tools/recipe_code.py), a short one in Python |

---

This document is licensed under [CC BY 4.0](LICENSE). Credit: Eidobrot, https://eidobrot.enelviento.com

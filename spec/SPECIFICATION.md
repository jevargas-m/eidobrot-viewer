# fractal-recipe/2: specification

The reference behind the [manifesto](MANIFESTO.md): every field, how the code is computed and how the image is painted. With this document
and the [test vectors](test-vectors.json), a program that has never seen Eidobrot can read a recipe and draw it.

**Must** marks what a conforming reader or renderer has to do.

1. [Rules](#1-rules)
2. [The file](#2-the-file)
3. [The recipe](#3-the-recipe)
4. [The formula language](#4-the-formula-language)
5. [Metadata](#5-metadata)
6. [The internal spelling](#6-the-internal-spelling)
7. [The code](#7-the-code)
8. [How it is painted](#8-how-it-is-painted)
9. [Inside a PNG](#9-inside-a-png)
10. [How the format grows](#10-how-the-format-grows)
11. [The orbit-regions render](#11-the-orbit-regions-render)

## 1. Rules

1. **A valid recipe stays valid forever,** with the same code.
2. **What is missing means the usual.** Every new field is optional, and its absence means what was done before it existed.
3. **Place decides.** Only what changes the figure goes inside `recipe`, and a reader that finds a field there it does not understand
   **must reject the recipe**. Outside `recipe`, it keeps what it does not understand and ignores it.
4. **Describe, do not program.** A formula is a text in a closed language, never code.
5. **Identity by numbers.** The code comes from the values: not from the order, the spacing or the language of the fields.

## 2. The file

A JSON object with three fields:

| Field | Value | If missing |
|---|---|---|
| `format` | `"fractal-recipe/2"`. A reader **must** reject a version higher than the ones it knows | read as the version the fields fit |
| `metadata` | an object, [section 5](#5-metadata) | nothing is said |
| `recipe` | an object, [section 3](#3-the-recipe) | required |

A bare recipe, just the object that would go in `recipe`, can also be read. The [JSON Schema](fractal-recipe.schema.json) checks the shape
and ranges of a complete file.

## 3. The recipe

Which figure it is. It can be painted again at any size.

| Field | Value | If missing |
|---|---|---|
| `model` | what is iterated: `formula` ([section 4](#4-the-formula-language)); `name`, for people; `julia`, from 0 to 1; and `c`, a real number from -2 to 2 | `z^2 + c`, with `julia` and `c` at 0 |
| `render` | `{"name": "buddhabrot"}`, or just the word; or `{"name": "orbit-regions", "regions": [...]}`, [section 11](#11-the-orbit-regions-render) | `buddhabrot` |
| `sampling` | `"metropolis"` or `"exact"`. `exact` only goes with views narrower than 1 | `metropolis` |
| `view` | `[re, im, width]`: a square of the complex plane, with its center and side | required |
| `aspect` | width over height, from 0.2 to 5 | 1 |
| `frame` | `[dx, dy, zoom, rotation]`: position inside the view, zoom in powers of 2, rotation in radians | required |
| `layers` | a list. Layers are added, so their order does not matter | required, except with `orbit-regions`, which has none |
| `background` | `[r, g, b]`, usually from 0 to 1 | required |

Each layer:

| Field | Value |
|---|---|
| `iterations` | `[minimum, maximum]`, whole numbers: it draws the orbits that escape at step n, with minimum <= n < maximum |
| `black` | from 0 to 1: the quantile of density that stays black |
| `span` | from 0 to 1: how much of the rest it takes to reach full brightness |
| `gamma` | the exponent of the brightness |
| `color` | `[r, g, b]`, added to the background times the brightness. A negative value subtracts |

**`julia` and `c`** join the Buddhabrot and Julia sets into one family. For each point p of the plane, z starts at `julia`·p, and the
constant of every step is (1 - `julia`)·p + `c`. At 0 it is the Buddhabrot; at 1, the Julia set of `c`. **The `c` in the formula is that
constant of every step; the parameter `c` is the real number that goes into it.** With `julia` at 0, `c` is ignored.

**Limits of the Eidobrot engine,** which are not part of the format: exactly 6 layers and `im` = 0 in the view. The viewer in this
repository takes from 1 to 24 layers and also needs `im` = 0. A renderer that cannot draw a valid recipe **must** say so and not draw a
different one.

## 4. The formula language

`model.formula` is one step of the iteration.

```
formula  = term "+ c"
term     = "z" | term "^" n | function "(" term ")"        n: a whole number from 2 to 8
function = "conj" | "abs" | "absre" | "absim"
```

| Function | What it does |
|---|---|
| `conj(x)` | changes the sign of the imaginary part |
| `abs(x)` | drops the sign of both parts: \|Re x\| + i·\|Im x\|. **It is not the modulus of x** |
| `absre(x)`, `absim(x)` | drops the sign of the real part, or of the imaginary part |

Spaces do not count. The **normal form**, the one to write, has at most one function on `z`, one power, and at most one function on the
result: `abs(conj(z)^3) + c`. An outer `conj` moves inside, which is the same thing. What does not fit that form is rejected.

| Formula | Registered name | Drawn in version 2 |
|---|---|---|
| `z^2 + c` | `mandelbrot` | yes |
| `z^3 + c` ... `z^8 + c` | `multibrot` | yes |
| `conj(z)^2 + c` | `tricorn` | yes |
| `absre(z^2) + c` | `celtic` | yes |
| `abs(z)^2 + c` | `burning_ship` | no: it lacks the mirror symmetry the maps rely on |
| `abs(z^2) + c` | | no, for the same reason |
| `conj(z)^3 + c` | | not yet; it does have the symmetry |

**The formula rules, not the name.** A name of your own is fine, but a registered name with another formula makes the recipe invalid. A
well-written formula that the reader cannot draw is rejected too, with a message that says so.

**Symmetry.** The maps assume the figure is the same above and below the real axis: the step of conj(z) must be the conjugate of the step
of z. `abs` and `absim` break that; `conj`, `absre` and powers do not.

## 5. Metadata

What travels with a recipe without changing the figure. It is all optional, and never enters the code.

| Field | Value |
|---|---|
| `name`, `author` | texts of 1 to 200 characters |
| `code` | the recipe's code. If it does not match, the file **must** be rejected: someone changed one without the other |
| `size` | the longest side of the photo it came with, in pixels |
| `volume` | `shadow`, `cloud` and `glow`, from 0 to 100: a finish the Eidobrot engine adds to a photo. A renderer that does not know it draws the recipe without it, and should say so |
| `provenance`, `notes` | free objects |
| `made_with` | a program and its version |

Any other field is kept and ignored. `metadata` cannot hold `format`, `recipe` or another `metadata`.

## 6. The internal spelling

The format was born inside a project that works in Spanish, and codes were computed from those names before it was shared. So a recipe has
**two spellings and one code**. You only need this section to compute codes or to read `receta-fractal/1` files.

| Where | Shared | Internal |
|---|---|---|
| file | `format`, `code`, `name`, `author`, `recipe`, `size`, `volume`, `provenance`, `made_with`, `notes` | `formato`, `codigo`, `nombre`, `autor`, `receta`, `tamano`, `volumen`, `procedencia`, `hecho_con`, `notas` |
| recipe | `view`, `aspect`, `frame`, `layers`, `background`, `sampling` | `vista`, `proporcion`, `encuadre`, `capas`, `fondo`, `muestreo` |
| layer | `iterations`, `black`, `span` | `rango`, `negro`, `amplitud` |
| sampling | `exact` | `exacto` |
| format | `fractal-recipe/2` | `receta-fractal/1` |

`gamma`, `color`, `julia` and `c` are spelled the same, and so is an `orbit-regions` `render`, whole. The internal spelling has no `metadata`: those fields sit next to `receta`. Instead
of `model`, it has `formula`, an object with `tipo` and its parameters:

| Shared formula | Internal `formula` |
|---|---|
| `z^2 + c` | `{"tipo": "mandelbrot"}` |
| `z^n + c` | `{"tipo": "multibrot", "potencia": n}` |
| `conj(z)^2 + c` | `{"tipo": "tricorn"}` |
| `absre(z^2) + c` | `{"tipo": "celta"}` |

`julia` and `c` go in the same object: `{"tipo": "tricorn", "julia": 0.2, "c": -0.75}`.

**Internal normal form.** Whatever has its usual value is not written: `render`, `sampling` when it is `metropolis`, `julia` or `c` at 0, `c`
when `julia` is 0, and the whole `formula` when it is just `{"tipo": "mandelbrot"}`.

## 7. The code

`eb-` and 10 characters. The same recipe always gives the same code, in any program.

1. **Numbers.** Each number v becomes a whole number: v times one million, rounded to the nearest, with exact ties going to even. Computed
   in double precision (IEEE 754): in Python, `round(float(v) * 1e6)`.
2. **Head.** A list with, in this order: view, aspect, frame, layers and background. Each layer is the list
   `[minimum, maximum, black, span, gamma, r, g, b]`, with the two step counts as they are and the rest in millionths. Layers are sorted from
   lowest to highest, comparing number by number.
3. **Sampling.** If it is `exact`, the text `"exacto"` is appended to the list.
4. **Everything else.** If the recipe, in internal normal form, has any other field, **a single object** with all of them is appended.
   In version 2 that can only be `formula` and, when it is `orbit-regions`, `render`. Inside it, at any depth: numbers as in step 1; texts, `true` and `false` as they are;
   lists in their order; object keys sorted; and nothing whose value is `null`.
5. **Text.** The list is written as JSON without spaces, with the keys of each object sorted, in UTF-8. This is the form of
   [JCS, RFC 8785](https://www.rfc-editor.org/rfc/rfc8785); as every number is already whole, there is no doubt about how to write it.
6. **Fingerprint.** The SHA-256 of that text. The **code** is `eb-` plus its first 50 bits in Crockford's base32, in lower case
   (`0123456789abcdefghjkmnpqrstvwxyz`).

```
[[-1040600,0,1260800],1353006,[52936,-135538,175861,-252185],[[3,6,581584,...],... the other layers],[52094,51359,0]]
[... the same ...,"exacto"]
[... the same ...,{"formula":{"potencia":3000000,"tipo":"multibrot"}}]
```

[`test-vectors.json`](test-vectors.json) gives recipes with their canonical text, SHA-256 and code, including numbers that fall exactly on a
tie. [`tools/recipe_code.py`](../tools/recipe_code.py) is this section in a few lines of Python.

Two numbers less than a millionth apart can be the same to the code. The short code is a handy name: with a million recipes, the chance that
any two different ones share a code is about 1 in 2,000. Where that matters, use the full SHA-256.

**The code identifies the recipe, not the pixels.** The same recipe at two sizes, or drawn by two programs, has the same code.

## 8. How it is painted

What a program needs to draw a recipe. The numbers are part of the version: they decide the figure, not only the grain. **The result is the
same figure, not the same pixels,** because orbits are chosen at random.

**1. Orbits.** For each starting point p, the formula is iterated from z = `julia`·p with the constant k = (1 - `julia`)·p + `c`:

| `formula` | One step |
|---|---|
| `z^2 + c` | z ← z² + k |
| `conj(z)^2 + c` | z ← conj(z)² + k |
| `absre(z^2) + c` | z ← \|Re(z²)\| + i·Im(z²) + k |
| `z^n + c` | z ← zⁿ + k |

Steps are counted from 0. The orbit escapes at the first step n with \|z\|² > 4.

**2. One map per layer.** The layer uses the orbits with minimum <= n < maximum. Every point z of each one before it escapes, after each step,
is recorded on a grid of 1024 x 1024 that covers `view`. **The imaginary axis runs across and the real axis runs down:** the Buddhabrot
stands upright. The map is then averaged with its left-right mirror image.

**3. Which starting points: `sampling`.** They come from a square centered at 0 with side 4 / max(`julia`, 1 - `julia`): from -2 to 2 with
`julia` at 0. Drawing them evenly at random gives the true density, but **that is not what `metropolis` does, and the figure changes.** In a
view 1.7 wide, uniform sampling erased the halo and the spines of a figure; repeating these chains brought them back. Recipes were chosen by
looking at maps made this way, so the chains are part of the figure:

- Per map, 200,000 Metropolis-Hastings chains over p. What a chain seeks is f(p): how many points of p's orbit fall in the view, and 0 if it
  does not escape within the layer's steps.
- Start: in each round, 2,000,000 random points from the whole square are tried, then 2,000,000 from the view. Those with f > 0 are kept in that
  order until there is one for each chain, for up to 20 rounds; if they do not suffice, they are repeated. Chains so start in the square
  whenever it gives enough points, which is nearly always.
- Each step proposes another point: with probability 0.1, a uniform one from the whole square; with 0.2, a uniform one from the view (if the
  chain is outside the view, that one is rejected); otherwise, the current one plus a Gaussian jump with σ = 0.005 view widths on each axis.
  It is accepted with probability min(1, f(new) / f(current)).
- The first 8 steps are not drawn. At each of the next 30, the orbit of the current point is recorded with weight 1 / f.
- Orbits from 50 to 5000 steps are computed once over the view `[-0.5, 0, 3]` on a 2048 grid, and each view reads its area from there with
  bilinear interpolation. For `z^2 + c` with `julia` at 0 that map was drawn evenly at random: it is the true density, with no mark of chains.
  For the other formulas it takes 400,000 chains of 100 steps.

With many steps this tends to the true density. With 30 it stays marked by its start, and that mark is the figure. **`exact`** seeds the
chains by picking each starting point with probability proportional to f, corrected for how it was drawn, and does give the true density: the
same as uniform sampling.

**4. Smoothing.** Each map goes through a Gaussian filter with σ = 0.8 pixels. If the layer's maximum is 200 or more, through another with
σ = 1.2; if it is 1000 or more, σ = 1.9 instead of 1.2.

**5. Brightness of each layer.** The values of the map are sorted (the engine takes one in three and keeps 1000 quantiles). `black` and `span`
are quantiles of that map, not densities, so they do not depend on how many orbits were drawn:

```
lo = quantile(black)
hi = max(quantile(black + (1 - black) * span), 1.25 * lo)
brightness = clamp((map - lo) / (hi - lo), 0.0001, 1) ^ gamma
```

**6. Color.** `image = clamp(background + sum of brightness * color over the layers, 0, 1)`, channel by channel. These are the values
of the file: no gamma conversion follows.

**7. Frame.** For an image of W x H pixels, with M = max(W, H), the pixel at column i and row j looks at this point of the map:

```
gx = (i + 0.5 - W/2) * 2/M        gy = (j + 0.5 - H/2) * 2/M
x = dx + (gx * cos(rotation) - gy * sin(rotation)) * 2^-zoom
y = dy + (gx * sin(rotation) + gy * cos(rotation)) * 2^-zoom
```

x and y run from -1 to 1 over the map: x across (imaginary) and y down (real). In the plane, `re = view.re + y * width/2` and
`im = view.im + x * width/2`. The map is read with bilinear interpolation, and outside it the edge value holds.

**8. Large sizes.** The 1024 map is enough to see the figure. To paint it larger, draw the framed area on a finer grid with more orbits,
and bring them to the scale of the 1024 one, by matching the mean of that area in both, so that the same `lo` and `hi` apply. The figure
must stay the one of the 1024 map: with `metropolis`, the chains of step 3 still work over the whole `view`. Chains that only look for the framed
area give another density, and in close framings another figure. **How to do this
well is up to each renderer,** and the best place to improve on this one: see [VALIDATION.md](../docs/VALIDATION.md).

## 9. Inside a PNG

A PNG can carry its recipe in an uncompressed `iTXt` chunk with the keyword `eidobrot`, holding the JSON in UTF-8. Many chats and social
networks strip it.

## 10. How the format grows

| What is added | How | What happens to what exists |
|---|---|---|
| A formula or a render | a new entry in this document, drawn by at least one program | nothing |
| A field in the recipe | optional, with the usual as its default. It enters the code by step 4 | earlier recipes keep their code; an old reader rejects those that use it |
| A field in the metadata | it is added | an old reader ignores it |
| Something that does not fit | version 3 | readers of version 2 reject it by its version |

Foreseen and not yet defined: other renders besides `buddhabrot` and `orbit-regions`, a choice of which projection of z and c is drawn, `c` with an imaginary part,
and color channels per layer. The renders and samplings with a reserved name are in the [manifesto](MANIFESTO.md#renders). `mix` and `finish`
are reserved for the Eidobrot engine's channel mixes and outside finishes: a reader of version 2 **must** reject a recipe that has them.

## 11. The `orbit-regions` render

Flat colors by what the orbit of each point does: whether it lasts, and which cycle it settles into. Nothing is drawn at random, so two
programs give the same picture, up to the softening of the edges.

```json
"render": {"name": "orbit-regions", "regions": [
  {"survives": 2, "color": [0.376471, 0.407843, 0.823529]},
  {"period": 1, "multiplier": 1, "color": [1, 0.478431, 0.301961]},
  {"period": 1, "multiplier": 0.6, "color": [0.082353, 0.07451, 0.168627]}
]}
```

`regions` has from 1 to 24, each of one of these two kinds:

| Region | The points p it covers |
|---|---|
| `{"survives": n, "color"}` | those whose orbit does not escape before step n, a whole number from 1 to 1000. Steps are counted from 0 and the orbit escapes at the first one with \|z\|² > 4, as in section 8: with n = 1, \|p\| <= 2 |
| `{"period": q, "multiplier": m, "color"}` | those whose orbit settles into an attracting cycle of exactly q points, from 1 to 12, whose multiplier is less than m, from 0.001 to 1 |

- **The orbit** starts at z = 0 and each step is z ← zⁿ + p. Only `z^2 + c` to `z^8 + c` with `julia` at 0 have this render: with one critical
  point, which is where the orbit starts, a point has at most one attracting cycle and its orbit goes to it.
- **The multiplier** is the size of the derivative along the cycle: the product of \|n·zⁿ⁻¹\| over its q points. It is 0 at the center of
  each bulb of the set and 1 at its edge, so `multiplier` 1 is the whole bulb, and less than 1 a piece of it around its center. For `z^2 + c` it
  is \|1 - sqrt(1 - 4p)\| for q = 1 and 4·\|p + 1\| for q = 2.
- **All the bulbs of a period** are covered, not only the large ones. With q = 3 there are three: two large ones beside the body, and the small copy of
  the set at -1.755.
- **Order matters.** Regions are painted over the `background` in the order of the list, and each covers the earlier ones: colors replace, they
  do not add. They go from 0 to 1. The code keeps that order.
- **There are no `layers` and no `sampling`:** a recipe with this render that has either is invalid. In the code, the list of layers is empty:
  `[[-500000,0,3300000],1000000,[0,0,0,0],[],[82353,74510,168627],{"render":{"name":"orbit-regions","regions":[...]}}]`.
- **The frame** is the one of section 8, step 7, and the color is computed at the point itself, not read from a map. Edges are softened by averaging
  the color of several points inside each pixel, in the values of the file. How many is up to each renderer.

---

This document is licensed under [CC BY 4.0](LICENSE). Credit: Eidobrot, https://eidobrot.enelviento.com

<div align="center">

<a href="https://eidobrot.enelviento.com">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/logo-dark.svg">
    <img src="assets/logo-light.svg" alt="Eidobrot" width="420">
  </picture>
</a>

### An open recipe for fractal images, and a small program that draws it

[![CI](https://github.com/jevargas-m/eidobrot-viewer/actions/workflows/ci.yml/badge.svg)](https://github.com/jevargas-m/eidobrot-viewer/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/license-MIT-15132B)](LICENSE)
[![Format](https://img.shields.io/badge/format-fractal--recipe%2F2-FF7A4D)](spec/MANIFESTO.md)
[![C++17](https://img.shields.io/badge/C%2B%2B-17-15132B)](CMakeLists.txt)
[![Platform](https://img.shields.io/badge/platform-Linux%20%7C%20macOS-15132B)](docs/PORTING.md)

[**Manifesto**](spec/MANIFESTO.md) · [Specification](spec/SPECIFICATION.md) · [Using it](docs/USAGE.md) · [Validating](docs/VALIDATION.md) · [Porting](docs/PORTING.md) · [Contributing](CONTRIBUTING.md) · [Gallery](https://eidobrot.enelviento.com)

<img src="docs/images/virgen.jpg" height="300" alt="Virgen: a pale figure in a dark violet cloak, on cream"> <img src="docs/images/classic.jpg" height="300" alt="The classic Buddhabrot, in blue and gold"> <img src="docs/images/tricorn.jpg" height="300" alt="A Tricorn, a three-pointed star in green and violet">

*Three recipes from [`examples/`](examples), drawn by this program.*

</div>

---

[Eidobrot](https://eidobrot.enelviento.com) looks for figures hidden in fractals. This repository is the part that lets anyone check what it
finds: **the format that says exactly which fractal an image is,** and a viewer that draws it on your own computer.

We publish it for two reasons:

- **So our work can be verified.** A figure in a fractal is only interesting if it is really there. Take the recipe, draw it, compare.
- **So rendering can get better.** The recipe fixes the figure and leaves the method open. If you can draw it faster, cleaner or larger,
  everyone's recipes improve with it.

## The manifesto

> **The recipe says what to draw. Renderers compete on how well they draw it.**

An image shared as pixels does not say how it was made. A recipe is a small JSON file that does, completely:

```json
{
  "format": "fractal-recipe/2",
  "metadata": {"name": "Classic Buddhabrot"},
  "recipe": {
    "model": {"name": "mandelbrot", "formula": "z^2 + c", "julia": 0, "c": 0},
    "render": {"name": "buddhabrot"},
    "sampling": "metropolis",
    "view": [-0.5, 0.0, 3.0],
    "aspect": 1.0,
    "frame": [0.0, 0.02, 0.05, 0.0],
    "layers": [
      {"iterations": [50, 500], "black": 0.35, "span": 1.0, "gamma": 0.9, "color": [1.0, 0.55, 0.2]},
      {"iterations": [20, 200], "black": 0.4, "span": 1.0, "gamma": 0.9, "color": [0.35, 0.45, 0.3]}
    ],
    "background": [0.01, 0.012, 0.035]
  }
}
```

<sup>Shortened to two of its six layers. The whole recipe is <a href="examples/classic.json"><code>examples/classic.json</code></a>.</sup>

| It says | With |
|---|---|
| **what is iterated** | `model`: the formula, written out in a closed language that is read and never executed |
| **what is drawn with it** | `render` and `sampling`: which orbits, and how they are chosen |
| **where to look** | `view`, `aspect` and `frame` |
| **how density becomes color** | `layers` and `background` |

What that gives you:

- **It can be drawn again,** at any size, by any program that follows the [specification](spec/SPECIFICATION.md).
- **It can be checked.** Each recipe has a code, such as `eb-ahfc7j43x4`, computed from its numbers. Same recipe, same code, in any program.
- **It lasts.** A valid recipe stays valid forever, with the same code. New fields are optional.
- **It does not lie quietly.** A program that finds something it does not understand in a recipe must reject it, not guess.

**[Read the manifesto →](spec/MANIFESTO.md)** There is also a [JSON Schema](spec/fractal-recipe.schema.json) and
[test vectors](spec/test-vectors.json) for writing a reader of your own.

## Quick start

On Linux, with CMake 3.16 or later and a C++17 compiler:

```bash
sudo apt install build-essential cmake git libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev
git clone https://github.com/jevargas-m/eidobrot-viewer.git
cd eidobrot-viewer
cmake -S . -B build
cmake --build build -j

build/viewer examples/virgen.json                                  # the window
build/viewer-min examples/classic.json --size 2048 --save photo.png    # or straight to a PNG
```

On macOS, with the Xcode Command Line Tools and CMake, the same `cmake` commands work without the `apt` line.

The build downloads [GLFW](https://www.glfw.org) and [Dear ImGui](https://github.com/ocornut/imgui). To build only the terminal program, for
the CPU and **with no downloads and no libraries**, use `-DVIEWER_GPU=OFF`.

| Option | What you get |
|---|---|
| (none) | `viewer` and `viewer-min` |
| `-DVIEWER_UI=OFF` | only `viewer-min`, without Dear ImGui |
| `-DVIEWER_GPU=OFF` | only `viewer-min`, for the CPU. The place to start a port |
| `-DVIEWER_NATIVE=ON` | uses everything your CPU has, but may not open on another computer |

Run the tests with `ctest --test-dir build`. They need no GPU and no display.

## The viewer

![The viewer window: the recipe's settings on the left, its image on the right](docs/images/viewer.jpg)

| Program | What it is |
|---|---|
| `viewer-min` | the basic engine, from the terminal: test the GPU, draw a recipe at any size, reframe it, show its settings |
| `viewer` | the same, plus a window to look around, zoom and save photos |

- **Works with or without a GPU.** OpenGL 4.3, or Metal on a Mac, if there is one; if not, all your CPU threads.
- **Photos up to 24 megapixels,** with the recipe inside the PNG, so a photo can be opened again as a recipe.
- **Every framing is a new recipe,** with its own code, ready to save and share.
- **Small enough to read.** Plain C++17, a core without libraries, and one interface to change for another platform.

```bash
viewer-min --test --size 4000                       # is there a GPU? how long would a 4000 px photo take?
viewer-min recipe.json --zoom 2 --right 25 --up 10  # frame it closer, then move
viewer-min recipe.json --info                       # only its settings and code
```

All the options are in [docs/USAGE.md](docs/USAGE.md).

## The logo is a fractal

<div align="center">
<img src="docs/images/logo-fractal.png" height="260" alt="A cat lying down, orange on navy: tail on the left, two ears and two dark eyes"> <picture><source media="(prefers-color-scheme: dark)" srcset="assets/symbol-dark.svg"><img src="assets/symbol-light.svg" height="260" alt="The same cat in two flat colors"></picture>

*Left, the fractal [`eb-dsmmbvdt8z`](assets/logo.json) as our engine painted it. Right, the logo: the same picture, traced in two flat colors.*
</div>

Nobody drew the cat. It is a piece of a Buddhabrot of `z^2 + c`, and this is its recipe:

<details>
<summary><b><code>eb-dsmmbvdt8z</code></b>, the whole recipe</summary>

```json
{
  "format": "fractal-recipe/2",
  "metadata": {"name": "The Eidobrot logo", "author": "Eidobrot", "code": "eb-dsmmbvdt8z"},
  "recipe": {
    "model": {"name": "mandelbrot", "formula": "z^2 + c", "julia": 0.333333, "c": 0},
    "render": {"name": "buddhabrot"},
    "sampling": "metropolis",
    "view": [-0.5, 0.0, 3.0],
    "aspect": 1.0,
    "frame": [0.1645902, 0.2051927, 1.6251055, 3.1085563],
    "layers": [
      {"iterations": [50, 500], "black": 0.0013376, "span": 0.0805674, "gamma": 0.945485, "color": [-0.8677515, -0.8611324, -0.7988623]},
      {"iterations": [5, 9], "black": 0.9914347, "span": 0.5937801, "gamma": 3.0, "color": [-0.4381188, 0.0266734, 0.0096786]},
      {"iterations": [20, 200], "black": 0.9329097, "span": 0.0738519, "gamma": 1.944052, "color": [0.7943974, 0.0664682, 0.022227]},
      {"iterations": [6, 14], "black": 0.9788612, "span": 0.0410988, "gamma": 2.9983013, "color": [-0.0395033, -0.0070947, -0.0021801]},
      {"iterations": [5, 9], "black": 0.995, "span": 0.087359, "gamma": 3.0, "color": [-1.1170696, -0.4246965, -0.1400422]},
      {"iterations": [50, 500], "black": 0.928023, "span": 0.2104031, "gamma": 3.0, "color": [0.8310009, 0.3445833, 0.1126655]}
    ],
    "background": [0.945098, 0.9372549, 0.9686275]
  }
}
```

</details>

The logo keeps the outline of the 640 px picture and moves each pixel to the nearer of two colors, `#FF7A4D` and `#15132B`. On a dark
background the cat is orange; on a light one, navy.

**This viewer does not draw that exact recipe the same way.** The logo comes from a preview the engine cuts out of a wider map. Drawn
directly, at such a close framing, the figure changes: the tail closes into a ring. Half a step further out, it does draw the cat:

```bash
build/viewer examples/cat.json                      # eb-92hj0ttvt4: the logo's recipe with `frame` zoom 1.125 instead of 1.625
```

<div align="center"><img src="docs/images/cat.jpg" height="260" alt="The same cat seen from a little further away, drawn by this viewer"></div>

Why the two differ is one of the [open problems](docs/VALIDATION.md).

## Two ports, one core

Everything about recipes and color is shared, in [`core/`](core). A port is only the part that walks the orbits on that platform's GPU, and
each one has its own folder:

| Port | Code | Uses the GPU through | Drawn on | By |
|---|---|---|---|---|
| **Linux** | [`ports/linux/`](ports/linux) | OpenGL 4.3 | NVIDIA RTX 5070 Laptop | Eidobrot |
| **macOS** | [`ports/macos/`](ports/macos) | Metal | Apple M6 | [ldelimon](https://github.com/ldelimon), in [#1](https://github.com/jevargas-m/eidobrot-viewer/pull/1) |

Both draw the same figure from the same recipe, with a correlation of 0.999 against the CPU. Without a usable GPU, every platform draws on the
CPU with [`core/tracer_cpu.cpp`](core/tracer_cpu.cpp). Yours could be the next one: [how to write a port](docs/PORTING.md).

## Check our work, or beat it

```bash
python3 tools/recipe_code.py examples/virgen.json   # the code, from a second, independent program
python3 tools/compare.py mine.png theirs.png        # how alike two renderings are (NumPy and Pillow)
```

Against photos from the original engine, this viewer gives a correlation of 0.989 to 0.995 in five of six, and 0.90 to 0.93 in the sixth, a very
close framing full of fine dots. What was measured, what was not, and the open problems we would love help with are in
[docs/VALIDATION.md](docs/VALIDATION.md).

## Status

Version 0.1.0, for Linux and macOS. Tested on the CPU and on an NVIDIA RTX 5070 Laptop; on macOS, with Metal, on an Apple M6 and
an M4. **Not tested on AMD, Intel or Windows:** the code is written with them in mind, and [reports and ports are welcome](docs/PORTING.md).

It draws `z^2 + c`, Tricorn, Celtic and `z^3` to `z^8`, with their Julia variants, as a Buddhabrot. Other renders have a reserved name in the
format and nobody drawing them yet.

## Contributing

Checking a recipe, trying the viewer on another computer and proposing a better algorithm all count. Start with
[CONTRIBUTING.md](CONTRIBUTING.md); everyone follows the [code of conduct](CODE_OF_CONDUCT.md). Security problems go through
[SECURITY.md](SECURITY.md).

## License

| What | License |
|---|---|
| The code, and everything not listed below | [MIT](LICENSE) |
| The [manifesto](spec/MANIFESTO.md) and the [specification](spec/SPECIFICATION.md) | [CC BY 4.0](spec/LICENSE): share and adapt them, giving credit to Eidobrot |
| The Eidobrot name and [logo](assets/README.md) | all rights reserved |

Anyone can write a program that reads or draws `fractal-recipe/2`, under any license. GLFW (zlib) and Dear ImGui (MIT) are downloaded when
building and keep their own licenses.

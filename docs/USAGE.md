# Using the viewer

There are two programs, and they draw with the same code. `viewer-min` does everything from the terminal; `viewer` adds a window. Try them
with the recipes in [`examples/`](../examples).

## viewer-min

```bash
viewer-min --test --size 4000                  # is there a GPU? how long would a 4000 px photo take?
viewer-min --test --size 4000 recipe.json      # and with this recipe
viewer-min recipe.json                         # draws it at 1200 px and saves it here, with its code in the name
viewer-min recipe.json --size 2048 --save photo.png
viewer-min recipe.json --megapixels 24         # the largest
viewer-min recipe.json --zoom 2 --right 25 --up 10   # framed closer, then 25 % to the right and 10 % up
viewer-min recipe.json --zoom 2 --save-recipe closer.json   # saves that framing as a recipe, without drawing
viewer-min recipe.json --info                  # only its settings
```

A recipe can also be a PNG made by the viewer or by Eidobrot, which carries it inside. While it draws, the terminal shows the progress and the time left:

```
[################..............] 55%  drawing, 4 s left
```

The bar goes to the error output, and only when that is a terminal, so scripts and logs stay clean. It returns 0 if all went well and 1 if not.

### All the options

`viewer-min RECIPE [options]`. With no arguments, or with `--help`, it prints this list.

| Option | What it does | Default |
|---|---|---|
| `--save PHOTO.png` | name of the photo; an existing file is replaced | `RECIPE-CODE-SIZE.png`, never over another file |
| `--logo` | the Eidobrot logo, in place of `RECIPE`. Its recipe, `assets/logo.json`, is built into the program | |
| `--size N` | longest side in pixels, from 64 up to 24 megapixels | 1200 |
| `--megapixels N` | instead of `--size`, from 1 to 24 | |
| `--quality N` | orbits per pixel, from 1 to 500: more means less grain and more time | 20 |
| `--transparent` | save without the background, with soft edges. Only for `orbit-regions` recipes: in a Buddhabrot the layers are added to the background, so there is nothing to cut out | |
| `--method recipe\|exact\|fast` | [how orbits are chosen](#how-orbits-are-chosen) | `recipe` |
| `--fast` | the fast track, the same as `--method fast` | |
| `--left N`, `--right N`, `--up N`, `--down N` | pan N percent of the photo's width or height | |
| `--zoom N` | zoom N times into the center; 0.5 zooms out to half | |
| `--save-recipe FILE.json` | save the recipe, with the new framing if there is one; replaces an existing file | |
| `--info` | print the settings and exit | |
| `--test` | test this computer; the recipe is optional | |
| `--engine auto\|gpu\|cpu` | `auto` uses the GPU if there is one; `gpu` fails if there is none when drawing | `auto` |
| `--threads N` | CPU threads | all |
| `--version`, `--help` | | |

Pan and zoom can be repeated and are applied in the order given: `--zoom 2 --right 25` is not the same as `--right 25 --zoom 2`.
A photo carries its recipe inside, so it can be opened again as one.

### How orbits are chosen

How orbits are looked for changes the figure, not just the grain, and most of all in close framings, which few orbits cross.

| Method | What it does |
|---|---|
| `recipe` | **the default**: what the recipe says. With `metropolis`, short chains over the recipe's whole view, started as the engine does: they leave a mark, and the figure was chosen with that mark |
| `exact` | the true density, with no mark, in any framing |
| `fast` | the fast track: chains only around the framing. **In close framings it can change the figure**, so do not validate an image with it |

A recipe with `sampling: exact` is always drawn exact. The program says which method it used.

### How close it can zoom

The closer the framing, the fewer orbits cross it, and a handful of them paints a figure that is not in the fractal. When that happens the viewer
says so and shows no picture: `viewer-min` saves no photo and returns 1. It depends on the recipe, the place and the method:

- **`recipe`** works over the whole view, so it runs out first. In `examples/virgen.json` that is between 20 and 30 times closer, at the usual quality.
- **`exact`** looks for the orbits of that framing and goes on until it has enough, which up close takes from seconds to a minute or more on the CPU. In the same recipe
  it paints 64 times closer, and not 400.

If it says it is too close, zoom out, raise the quality or choose `exact`, as the message suggests.

### Testing the GPU

```bash
viewer-min --test                              # and the time for a 1200 px photo
viewer-min --test --size 4000                  # for a 4000 px photo
viewer-min --test --size 4000 recipe.json      # and with your own recipe
```

1. **It looks for a GPU** and prints `GPU: yes` with its name, or `GPU: no` with the reason. A GPU that the system emulates on the CPU
   does not count.
2. **It draws two simple fractals** at 384 px, the classic Buddhabrot and a Tricorn, on the GPU and then on the CPU, to compare. They are
   saved in the current folder as `test-1-gpu.png`, `test-1-cpu.png` and so on: open them to see that the drawing is right. Files with
   those names are replaced.
3. **It estimates the time** for the size you ask, by measuring each layer for a moment at that size and working out the total.

Each result is a line like this one, from a computer without a GPU:

```
CPU  Tricorn: 384 px in 8 s; at 600 px it would take 9 s
```

Times are estimates: each recipe takes a different time, mostly depending on how long its orbits are. For a closer one, give your recipe.
`--engine gpu` or `--engine cpu` tests only that one, and `--quality` changes the estimate too.

| If it says | It means |
|---|---|
| `could not use the display` | there is no desktop, for example over SSH. The program reaches the GPU through a hidden window |
| `the system emulates one on the CPU` | the graphics driver is missing or not in use |
| `built without GPU support` | it was built with `-DVIEWER_GPU=OFF` |
| the wrong card's name | on a laptop with two cards, Linux usually picks the integrated one. For the NVIDIA, put `__NV_PRIME_RENDER_OFFLOAD=1 __GLX_VENDOR_LIBRARY_NAME=nvidia` before the command |

Without a GPU everything still works, on the CPU.

## viewer

```bash
viewer                                         # the window
viewer recipe.json --window 1600x1000          # with a recipe, and a window of that size in pixels
```

It takes all the options above too. With `--save`, `--save-recipe`, `--info` or `--test` it opens no window.

In the window you drop a recipe, open it or paste its JSON. The wheel zooms where the cursor is, dragging moves, and a double click zooms
to twice the size. The arrow keys, or the *Pan* buttons, move a tenth of the photo, and a hundredth with Shift; `+` and `-` zoom. Every new
framing is another recipe, with its own code, and can be saved.

**Photos** come in ready sizes, from 1 to 24 megapixels, or a custom one. The menu shows the pixels and MB of each: the PNG
is not compressed, so its weight is known before drawing. *Test this computer* is the test mode.

## What it draws and what it does not

It reads `fractal-recipe/2`, and also `fractal-recipe/1` and `receta-fractal/1`, and writes the first. It draws `z^2 + c`, Tricorn, Celtic and
`z^3` to `z^8`, with their Julia part, and both samplings. It also draws
[`orbit-regions`](../spec/SPECIFICATION.md#11-the-orbit-regions-render), flat colors for `z^2 + c` to `z^8 + c`, always on the CPU; there `--quality` is the
points per pixel that soften the edges, and `--method` changes nothing. With `--transparent`, or *Transparent background* in the
window, the photo is saved without its background. The recipe and its code stay the same. The `eb-...` code is computed and checked: if the file states another one, it does
not open.

- **It rejects** what it cannot do and would change the figure: channel mixes, outside finishes and other formulas.
- **No volume** (shadow, cloud and glow): it says so and draws without it.
- **Views centered on the real axis**, with `im` = 0.
- **Up to 24 megapixels.** Memory grows with the size and with how many different step ranges the recipe has: about 200 MB for each at 24.

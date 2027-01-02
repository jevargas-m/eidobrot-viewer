# Changelog

The viewer follows [semantic versioning](https://semver.org). The format has its own version, in the `format` field of each recipe.

## Unreleased

First public version, 0.1.0, for Linux and macOS.

- **Format:** manifesto, specification, JSON Schema and test vectors of `fractal-recipe/2`.
- **Renders:** `buddhabrot`, and `orbit-regions`, which gives flat colors by how long each point's orbit lasts and which cycle it settles into.
  `examples/eyes.json` and `examples/eidobrot.json` use it, and `--transparent` saves them without a background.
- **`viewer-min`:** draws a recipe from the terminal at up to 24 megapixels, reframes it and tests the computer.
- **Method:** by default a recipe is drawn with the sampling it states, over its whole view. `--method exact` gives the true density, and `--fast`
  the previous shortcut, which could change the figure in close framings.
- **Close framings:** `exact` looks for orbits until it has enough, and keeps the same exposure from one zoom to the next. Where there are too few to paint
  the figure, with any method, the viewer says so instead of showing a false one.
- **Progress:** the bar and the time left follow the measured cost of each layer.
- **`viewer`:** the same, plus a window to look around, zoom and save.
- **Engines:** CPU, and GPU through OpenGL 4.3 or, on macOS, Metal, by ldelimon. Each port has its folder in `ports/`.
- **Tools:** `recipe_code.py`, an independent check of codes, `compare.py`, to compare two renderings, and `validate.py`, to check a published image
  against its recipe.
- **Logo:** Eidobrot, a figure this viewer paints from the recipe `eb-1evpczvez5`, in `assets/logo.json`. It is built in: `--logo` draws it without a file.

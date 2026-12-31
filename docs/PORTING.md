# Porting the viewer

Linux was the first port; macOS on Apple silicon is the second. The code was written to travel: C++17, a core with no libraries, and a single interface that
changes from one kind of hardware to another.

| Platform | State |
|---|---|
| Linux, CPU | works; tested in CI |
| Linux, NVIDIA, OpenGL 4.3 | works; tested on an RTX 5070 Laptop |
| Linux, AMD or Intel | same code, **not tested** |
| Windows | the code has the needed branches, **not tested** |
| macOS, Apple silicon, Metal | works; tested on an M6 and an M4 |
| macOS, Intel | same code, **not tested** |
| Browser | not started: it would need a WebGPU tracer |

If you run it somewhere that is not tested, [tell us](https://github.com/jevargas-m/eidobrot-viewer/issues/new/choose), also when it works.

## Where things are

| File | What it does |
|---|---|
| `core/recipe.*`, `core/json.*` | read, check and write recipes; the code; zoom and framing |
| `core/tracer.hpp` | the interface of whoever walks the orbits. **The only thing that changes between platforms** |
| `core/tracer_cpu.cpp` | on the CPU, with all its threads. Common to every platform, and the reference for the ports |
| `ports/linux/tracer_opengl.cpp` | **the Linux port:** on the GPU, with OpenGL 4.3 compute shaders |
| `ports/macos/tracer_metal.mm` | **the macOS port:** on the GPU of a Mac, with Metal compute. The same chains as the OpenGL one |
| `core/drawing.*` | which orbits to ask for, tones, grain, color and PNG |
| `core/parallel.hpp` | splitting work over threads |
| `app/cli.*` | the command line, the progress bar and saving photos: everything `viewer-min` is |
| `app/machine.*` | choosing GPU or CPU, and the test mode |
| `app/context_glfw.cpp` | reaches the GPU. `context_none.cpp` takes its place in a build without one |
| `app/window.cpp`, `app/logo.hpp` | the window, only in `viewer` |
| `app/min.cpp`, `app/main.cpp` | the two programs, one line each |

An image goes through them like this: `Recipe::open` reads and checks the recipe; `Drawing::set` decides which maps it needs; `Drawing::advance`
asks the `Tracer` for orbits, a moment at a time; `Drawing::painting` hands over what there is so far; `Painting::paint` removes the grain and
applies tones and color; `save_png` writes it with the recipe inside.

## Step by step

1. **Build without a GPU:** `cmake -S . -B build -DVIEWER_GPU=OFF`. It downloads nothing and needs only a compiler. Get `ctest` to pass.
2. **Save reference images** with the CPU: `viewer-min examples/classic.json --engine cpu --save cpu.png`.
3. **Write a `Tracer`** for your platform, in its own folder under [`ports/`](../ports):

   | Function | What it must do |
   |---|---|
   | `name`, `is_gpu` | say who it is |
   | `visits` | for each point given, how many times its orbit passes through the window; 0 if it does not escape within the range |
   | `open` | prepare a histogram in two halves, filled with zeros, and return its id. With seeds, chains start from them |
   | `run` | walk up to that many orbits, or for that long, into one of the halves. Return how many it walked |
   | `read` | copy one half out, as floats |
   | `close` | free it |

   The two halves must be independent: the grain is measured by comparing them.
4. **Offer it** in `choose_tracer`, in `app/machine.cpp`, falling back to the CPU when it is not available. Add your
   folder to `CMakeLists.txt` and to the tables in `ports/README.md` and the main README, with your name.
5. **Compare** with `tools/compare.py`, following [VALIDATION.md](VALIDATION.md).

**Keep the constants in `tracer.hpp` and `drawing.cpp`:** steps that are not drawn, chain lengths, jump sizes. They are part of how a recipe
looks, not tuning. Speed must come from elsewhere.

Without a GPU, the OpenGL path can be checked with an emulated one: `xvfb-run viewer-min RECIPE --engine gpu --save photo.png`.

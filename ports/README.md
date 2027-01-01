# Ports

One folder per platform. Each holds a single thing: the `Tracer` that walks the orbits on that platform's GPU, behind the interface in
[`core/tracer.hpp`](../core/tracer.hpp).

| Port | Code | Uses the GPU through | Drawn on | By |
|---|---|---|---|---|
| **Linux** | [`linux/`](linux) | OpenGL 4.3 | NVIDIA RTX 5070 Laptop | Eidobrot |
| **macOS** | [`macos/`](macos) | Metal | Apple M6 | [ldelimon](https://github.com/ldelimon), in [#1](https://github.com/jevargas-m/eidobrot-viewer/pull/1) |

**CUDA** was tried and left out: [what it gained](../docs/VALIDATION.md#speed).

**Windows** would use the Linux port, because OpenGL 4.3 is the same there. It has not been tested.

`CMakeLists.txt` picks the folder: `macos/` on a Mac and `linux/` everywhere else. The CPU is not a port: it is common to all of them, in
[`core/tracer_cpu.cpp`](../core/tracer_cpu.cpp), and it is what they are compared with.

To add one, follow [docs/PORTING.md](../docs/PORTING.md).

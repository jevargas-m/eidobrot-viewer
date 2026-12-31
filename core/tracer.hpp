// The only thing that changes from one platform to another: whoever walks the orbits. To port the viewer (Metal, Vulkan, WebGPU, CUDA...)
// write another class like these; the rest of the core does not notice. See docs/PORTING.md.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "recipe.hpp"

struct Orbits {                                                       // which ones: those that escape in [minimum, maximum) steps
    Formula formula;
    int minimum = 0, maximum = 0;
};

struct Canvas {                                                        // where they land: a rotated rectangle of the plane, in pixels
    double re = 0, im = 0, half = 1, rotation = 0;                        // half: half the longest side
    int width = 0, height = 0;
    size_t pixels() const { return size_t(width) * size_t(height); }
};

// Orbits are found by Metropolis-Hastings chains: they prefer the ones that pass through a square window, and each one deposits 1 spread
// over its visits. There are two ways to start them:
//   metropolis  the usual one: from any orbit that passes. The chains are short and do not settle into the true distribution. The tones of
//               almost every recipe were chosen on those slightly biased maps, so the engine's numbers are repeated here: with more
//               accurate maps, many recipes look different.
//   exact       from seeds already distributed as they should end up (Drawing::make_seeds)
constexpr int BURN_IN = 8;                                              // steps of each chain that are not drawn
constexpr double JUMP = 5e-3, ANYWHERE_PART = .1, WINDOW_PART = .2;          // short jump, in window widths; and which part jumps anywhere, or anywhere in the window
constexpr int ATTEMPTS = 5000;                                         // to find a place to start
constexpr double ORBIT_WEIGHT = 1024;                                   // what each orbit spreads over its visits: added up in integers

struct Point { float x = 0, y = 0; };                                 // x is the real axis

struct Window {
    double re = 0, im = 0, width = 1;
    bool contains(double x, double y) const { double a = x - re, b = y - im, m = width / 2; return a <= m && a >= -m && b <= m && b >= -m; }
    bool mirrored() const { return im == 0; }                            // centered on the axis: each orbit is drawn with its reflection
};

class Tracer {
public:
    virtual ~Tracer() = default;
    virtual std::string name() const = 0;
    virtual bool is_gpu() const = 0;
    // How many times the orbit of each point passes through the window; 0 if it is not one of those wanted
    virtual void visits(const Orbits&, const Window&, const std::vector<Point>& p, std::vector<float>& result) = 0;
    // A histogram in two independent halves: comparing them tells how much is noise. Without seeds, `metropolis`
    virtual int open(const Orbits&, const Canvas&, const Window&, int steps, const std::vector<Point>& seeds) = 0;
    virtual uint64_t run(int id, int half, uint64_t count, double seconds) = 0;      // walks up to that many orbits or that long; returns how many
    virtual void read(int id, int half, std::vector<float>& result) = 0;
    virtual void close(int id) = 0;
};

std::unique_ptr<Tracer> cpu_tracer(int threads = 0);                 // 0: all

// Only on macOS, in builds with a GPU (VIEWER_METAL). Throws Error if there is no Metal
std::unique_ptr<Tracer> metal_tracer();

using GLLoader = void* (*)(const char*);
// Needs a current OpenGL 4.3 context. Throws Error if it cannot. `emulated`: accept a GPU emulated by the CPU, for testing.
std::unique_ptr<Tracer> opengl_tracer(GLLoader load, bool emulated = false);

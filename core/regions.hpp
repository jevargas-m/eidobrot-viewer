// The `orbit-regions` render (../spec/SPECIFICATION.md, section 11): flat colors by what the orbit of each point does. Every point is computed
// on its own and nothing is drawn at random, so it needs neither a tracer nor a GPU.
#pragma once
#include <chrono>

#include "recipe.hpp"

// What the orbit of c does when it starts at 0: the step at which it escapes, or the cycle it settles into
struct Fate {
    int escape = -1;                                                   // -1: it does not
    int period = 0;                                                    // 0: none found
    double multiplier = 1;                                             // |derivative| along the cycle: 0 attracts the most, 1 no longer does
};
Fate fate_of(int power, double re, double im, int steps, int longest_period);       // steps: how far escape matters

class RegionDrawing {
public:
    void set(const Recipe& r, int side, int samples);                  // samples per pixel, rounded to a square grid
    bool advance(double seconds);                                     // false when nothing is left
    bool ready() const { return row >= rows(); }
    bool has_picture() const { return row >= size_t(height); }
    double progress() const { return rows() ? double(row) / double(rows()) : 0; }
    double time_left(double test);
    std::array<int, 2> size() const { return {width, height}; }
    std::vector<std::array<float, 3>> pixels() const;                  // the mean of the samples so far
    std::vector<float> coverage() const;                               // how much of each pixel some region covers; the rest is background

private:
    Recipe r;
    int width = 0, height = 0, grid = 0, steps = 0, longest_period = 0;
    size_t row = 0;                                                    // rows done, over all the passes: each pass adds one sample to every pixel
    std::vector<std::array<float, 3>> sum;
    std::vector<float> covered;                                        // samples that fall in some region
    size_t samples_in(size_t y) const { return row / size_t(height) + (y < row % size_t(height)); }
    size_t rows() const { return size_t(height) * size_t(grid) * size_t(grid); }
    void draw(size_t from, size_t to);
};

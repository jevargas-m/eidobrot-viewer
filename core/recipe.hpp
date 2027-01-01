// A recipe in the fractal-recipe/2 format (../spec/SPECIFICATION.md): which fractal an image is. Reads it, checks it and computes its code.
#pragma once
#include <array>
#include <string>
#include <vector>

#include "json.hpp"

struct Formula {
    enum Type { Mandelbrot, Tricorn, Celtic, Multibrot } type = Mandelbrot;
    int power = 2;
    double julia = 0, c = 0;                                           // z starts at julia*p; each step adds (1 - julia)*p + c
    bool is_classic() const { return type == Mandelbrot && julia == 0; }
    double box() const { return 4 / (julia > 0.5 ? julia : 1 - julia); }      // side of the square p is taken from
    const char* name() const;
    bool operator==(const Formula& o) const { return type == o.type && power == o.power && julia == o.julia && c == o.c; }
};

struct Layer {
    int minimum = 0, maximum = 0;                                        // draws the orbits that escape in [minimum, maximum) steps
    double black = 0, span = 1, gamma = 1;
    std::array<double, 3> color{};
};

// One flat color of the `orbit-regions` render: where the orbit does not escape before a step, or where it settles into a cycle
struct Region {
    int survives = 0;                                                  // used when period is 0
    int period = 0;
    double multiplier = 1;                                             // only where the cycle attracts more than this, from 0 to 1
    std::array<double, 3> color{};
};

struct Recipe {
    std::array<double, 3> view{};                                     // re, im, width
    double aspect = 1;
    std::array<double, 4> frame{};                                  // dx, dy, zoom (powers of 2), rotation
    std::vector<Layer> layers;
    std::vector<Region> regions;                                       // instead of layers, when the render is `orbit-regions`
    std::array<double, 3> background{};
    bool exact = false;
    Formula formula;

    // What travels with it without changing the figure
    std::string name, author;
    std::vector<std::string> notes;                                   // how this drawing may differ from the original

    double half() const;                                              // half the longest side, in the plane
    std::array<double, 2> center() const;                              // re, im
    std::array<double, 2> plane(double x, double y) const;             // the point re, im at that fraction of the image
    std::array<double, 2> fraction(double re, double im) const;        // and the other way around
    int side_for(double megapixels) const;                                   // the longest side that gives those megapixels
    std::array<int, 2> dimensions(int side) const;                        // width and height with that longest side

    void zoom_at(double factor, double x, double y);                   // factor > 1 zooms in; (x, y), in fractions of the image, stays put
    void look(double x, double y) { drag(-x, -y); }                  // moves the frame: x > 0 goes right, y > 0 goes down
    void round_frame();                                                  // to the decimals it is written with: the code is that of what ends up in the file
    void drag(double x, double y);                                    // drags the image by that fraction of its width and height

    bool by_regions() const { return !regions.empty(); }

    std::string canonical() const;
    std::string code() const;                                        // eb-...
    Json to_json() const;                                               // the complete file: format, metadata and recipe

    static Recipe from_json(const Json& j);                              // a bare recipe or a complete file. Throws Error
    static Recipe from_text(const std::string& s) { return from_json(Json::read(s)); }
    static Recipe open(const std::string& path);                      // a .json, or a PNG made by Eidobrot or by this viewer
};

std::string sha256(const std::string& s);                              // 32 bytes
std::string read_file(const std::string& path);
void write_file(const std::string& path, const std::string& data);

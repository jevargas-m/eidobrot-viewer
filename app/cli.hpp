// The command line: the whole program, without a window. viewer-min is just this; viewer adds the window.
#pragma once
#include "machine.hpp"

struct Options {
    std::string path;                                                  // of the recipe; empty if none was given
    Mode mode = Mode::Auto;
    int threads = 0, quality = 20;
    Method method = DEFAULT_METHOD;
    bool logo = false;                                                 // the Eidobrot logo instead of a recipe
    bool transparent = false;                                          // the photo, without its background
    int width = 1280, height = 820;                                      // of the window
    std::vector<Reframe> steps;
};

int run_cli(int n, char** v, int (*window)(const Options&));             // nullptr if there is no window

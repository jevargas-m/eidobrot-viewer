// What this computer has: the OpenGL context, who will walk the orbits and how long it takes.
#pragma once
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "drawing.hpp"

struct GLFWwindow;
enum class Mode { Auto, Gpu, Cpu };

// A window with its OpenGL, visible or not. context_glfw.cpp implements it; context_none.cpp builds without a GPU or libraries
class Context {
public:
    Context(bool visible, const char* title, int width = 1280, int height = 820);
    ~Context();
    static void* proc(const char* name);                          // the OpenGL function with that name
    Context(const Context&) = delete;
    GLFWwindow* window = nullptr;                                     // nullptr if none can be opened here
    bool compute = false;                                              // it reached OpenGL 4.3
    std::string reason;                                                // if something is missing, what
};

// The GPU if possible; otherwise the CPU, with the reason in `reason`. Mode::Gpu also accepts an emulated GPU.
std::unique_ptr<Tracer> choose_tracer(Mode m, const Context& c, int threads, std::string& reason);

struct Reframe { double x, y, zoom; };                                    // move the frame by those fractions of the photo, then zoom
Recipe reframed(Recipe r, const std::vector<Reframe>& steps);

const std::vector<Recipe>& simple_recipes();                                // the two used by the test

// Test mode: paints the simple recipes with each tracer and estimates how long a photo of that side would take
class Test {
public:
    struct Measurement {
        std::string engine, recipe;
        bool gpu = false;
        Picture picture;                                                 // only for the simple recipes
        double seconds = 0, estimated = 0;                             // painting it at SIDE; and at `side`
    };
    static constexpr int SIDE = 384;
    Test(std::vector<Tracer*> tracers, int side, int quality, const Recipe* own, Method method = DEFAULT_METHOD);
    bool advance(double seconds);                                     // false: finished
    double progress() const;                                           // from 0 to 1
    std::string what() const;                                           // what it is doing
    std::vector<Measurement> results;
    const int side, quality;
    const Method method;

private:
    std::vector<Tracer*> tracers;
    std::vector<Recipe> recipes;
    size_t i = 0;
    std::unique_ptr<Drawing> d;
    double spent = 0;
};

std::string duration_text(double s);                                        // "2 min"
Recipe logo_recipe();                                                  // Eidobrot, from assets/logo.json: built in, for --logo
std::string size_text(const Recipe& r, int side, bool transparent = false);                         // "2.6 megapixels, 7.8 MB"
std::string free_name(const std::filesystem::path& folder, const std::string& base, const char* extension);   // a name that overwrites nothing

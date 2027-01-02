// From recipe to image, step by step: it can be looked at halfway and keeps refining.
#pragma once
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "recipe.hpp"
#include "regions.hpp"
#include "tracer.hpp"

constexpr int MIN_SIDE = 64, MAX_MEGAPIXELS = 24;                      // smallest longest side in pixels, and largest photo in megapixels
constexpr int MAX_SIDE = 11000;                                     // 24 megapixels at the most elongated aspect

constexpr char NO_TRANSPARENCY[] = "only orbit-regions recipes can go without a background: in a buddhabrot the layers are added to it, so there is nothing to cut out";

struct Picture {
    int width = 0, height = 0;
    std::vector<unsigned char> rgb;
    std::vector<unsigned char> alpha;                                  // empty if it is opaque, which is the usual
};

// What painting needs, apart from the tracer: it can run on another thread while orbits continue
struct Painting {
    struct Tone { size_t map; float lo, hi, gamma; std::array<float, 3> color; };
    struct Map { std::vector<float> a, b; };       // two halves, already on the scale of the whole view
    int width = 0, height = 0;
    std::vector<Map> maps;
    std::vector<Tone> tones;
    std::array<float, 3> background{};
    std::vector<std::array<float, 3>> flat;                            // already colored, pixel by pixel: the `orbit-regions` render
    std::vector<float> coverage;                                       // and how much of each pixel is not background
    std::string doubt;                                                 // why this picture cannot be trusted: too few orbits for so close a framing. Empty if it can
    bool fine = false;                                                 // remove grain carefully (slow) or with one broad blur
    Picture paint(bool transparent = false);                           // consumes the maps. transparent: without its background, only for `orbit-regions`
};

// How orbits are chosen. Recipe: as it says; with `metropolis`, like the engine's maps it was chosen on. Exact: the true density, without the mark
// of the chains. Fast: only the window of the framing, like the engine's large finish; up close it can change the figure
enum class Method { Recipe, Exact, Fast };
constexpr Method DEFAULT_METHOD = Method::Recipe;                       // when none is asked for

class Drawing {
public:
    explicit Drawing(Tracer& t) : t(t) {}
    ~Drawing() { release(); }
    Drawing(const Drawing&) = delete;

    void set(const Recipe& r, int side, int samples = 20, Method m = DEFAULT_METHOD);          // samples: orbits per pixel for each layer. Starts over
    bool advance(double seconds);                                     // works for about that long; false when nothing is left
    bool ready() const { return r.by_regions() ? regions.ready() : stage >= 4 || given_up; }
    bool has_picture() const { return r.by_regions() ? regions.has_picture() : stage >= 2 || given_up; }
    double progress() const;                                           // from 0 to 1
    Painting painting();
    double time_left(double test);                                    // seconds of orbits for the whole photo, timing each layer for that long
    double reference_seconds() const { return ref_seconds; }                    // seconds spent on the whole view: they do not depend on size

private:
    struct Reference { std::vector<float> map, quantiles; double mass = 0; };         // the whole view: tells how much density `black` and `span` are
    struct Search;                                                     // for the seeds of an exact map: it can take long, so it goes round by round
    enum class Start { Loose, Engine, Exact };
    struct Map {
        Orbits o;
        Canvas c;
        Window v;
        int steps = 0;                                                 // of each chain
        Start start = Start::Loose;                                    // where its seeds come from
        int id = 0;
        double done[2] = {}, goal = 0;
        double cost = 0;                                               // seconds per orbit, from the last stretch
        bool empty = false;
        std::shared_ptr<Search> search;                                // while it goes on
        bool needed = true;                                            // it can be seen in the photo, so it is worth a long search for seeds
        double seeds = 0, mass = 0;                                    // only exact maps: how many independent seeds were found, and the visits to the window per orbit of the plane
    };
    struct Range { int minimum, maximum; std::string key; Map ref{}, detail{}; };
    Tracer& t;
    Recipe r;
    RegionDrawing regions;                                             // does all the work when the recipe is made of regions
    std::vector<Range> ranges;
    std::map<std::string, Reference> references;                          // finished references: zooming does not repeat them
    Method method = DEFAULT_METHOD;
    int stage = 0;
    size_t turn = 0;
    double ref_seconds = 0, spent = 0;
    bool given_up = false;                                             // there is no way to find enough orbits for this framing

    void release();
    std::string ref_key(const Range& g) const;
    bool find_seeds(Map& m, double seconds, std::vector<Point>& seeds);
    std::vector<Point> engine_seeds(const Map& m);
    bool prepare(Map& m, double seconds);
    bool step(Map& m, double part, double seconds);
    Reference make_reference(Range& g);
    double mean(const Reference& f, const Canvas& c) const;
    double close_mean(const Range& g, const Reference& f, double total) const;
    bool is_close() const;
    bool lacks_seeds(const Map& m) const;
    bool shows(Range& g);
    std::string doubt(const Painting& p) const;
    double missing(const Map& m, double part = 1) const { return m.empty ? 0 : std::max(0., m.goal * part - m.done[0] - m.done[1]); }
};

double png_size(int width, int height, bool transparent = false);         // bytes in the file: it is not compressed, so it is known before painting
void save_png(const std::string& path, const Picture& im, const Recipe* r = nullptr);      // with the recipe inside

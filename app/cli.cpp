#include "cli.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <sstream>

#ifdef _WIN32
#include <io.h>
static bool is_terminal() { return _isatty(_fileno(stderr)) != 0; }
#else
#include <unistd.h>
static bool is_terminal() { return isatty(fileno(stderr)) != 0; }
#endif

static std::string help_text(bool window) {
    const std::string program_name = window ? "viewer" : "viewer-min";
    return program_name + (window ? R"( [RECIPE] [options]

RECIPE is a .json, or a PNG that carries its recipe inside; or --logo.
With no other options it opens the window.

  --window WxH         window size in pixels, such as 1600x1000 (1280x820)

  --save PHOTO.png     draw the photo without opening the window
)" : R"( RECIPE [options]
viewer-min --logo [options]
viewer-min --test

RECIPE is a .json, or a PNG that carries its recipe inside.
With no other options it draws the photo and saves it here, with its code in the name.

  --save PHOTO.png     save the photo with this name
)") + R"(  --logo               the Eidobrot logo, in place of RECIPE: it is a fractal, built in
  --size N             longest side in pixels, from 64 (1200); up to 24 megapixels
  --megapixels N       instead of --size, from 1 to 24
  --quality N          orbits per pixel, from 1 to 500 (20): more means less grain
  --transparent        without the background; only for orbit-regions recipes
  --method recipe|exact|fast
                       how orbits are chosen (recipe)
  --fast               fast track, the same as --method fast: in close framings it can
                       change the figure

  --left N, --right N, --up N, --down N
                       pan the framing N percent of the photo's width or height
  --zoom N             zoom N times into the center; 0.5 zooms out to half
                       These can be repeated, and are applied in the order given

  --info               print the recipe's settings and exit
  --save-recipe FILE.json
                       save the recipe, with the new framing if there is one
  --test               draw two simple fractals, say whether there is a GPU and estimate
                       the time for a photo of --size; with RECIPE, for yours too

  --engine auto|gpu|cpu  (auto)
  --threads N          CPU threads (all)
  --version, --help

https://eidobrot.enelviento.com
)";
}

// The progress bar, on the error output. If that is not a terminal, it writes nothing
class ProgressBar {
public:
    void put(double p, const std::string& what) {
        if (!active) return;
        p = limit = std::max(p, limit);                                  // never go back
        using Clock = std::chrono::steady_clock;
        const double elapsed = std::chrono::duration<double>(Clock::now() - t0).count();
        const int filled = int(p * WIDTH);
        std::string s = "[" + std::string(size_t(filled), '#') + std::string(size_t(WIDTH - filled), '.') + "] " + std::to_string(int(p * 100)) + "%  " + what;
        if (p > .05 && p < 1 && elapsed > 1) s += ", " + duration_text(elapsed * (1 - p) / p) + " left";
        s.resize(std::min<size_t>(s.size(), 100));
        const size_t length = s.size();
        s.resize(std::max(length, before), ' ');
        before = length;
        std::cerr << "\r" << s << std::flush;
    }
    void clear() {
        if (active && before) std::cerr << "\r" << std::string(before, ' ') << "\r" << std::flush;
        before = 0;
    }
    ~ProgressBar() { clear(); }

private:
    static constexpr int WIDTH = 30;
    const bool active = is_terminal();
    size_t before = 0;
    double limit = 0;
    const std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
};

static void title(const Recipe& r) {
    std::cout << r.code() << (r.name.empty() ? "" : "  " + r.name) << (r.author.empty() ? "" : ", by " + r.author) << "\n";
}

static std::string how(const Recipe& r, Method m) {
    if (r.by_regions()) return "drawn point by point, on the CPU";
    return r.exact || m == Method::Exact ? "drawn exact" : m == Method::Recipe ? "drawn as the recipe says, metropolis" : "drawn with the fast track: close framings can change";
}

static void print_info(const Recipe& r, Method m) {
    title(r);
    std::cout << "  formula    " << r.formula.name();
    if (r.formula.julia != 0) std::cout << ", julia " << r.formula.julia << ", c " << r.formula.c;
    std::cout << "\n  " << (r.by_regions() ? "render     orbit-regions; " : r.exact ? "sampling   exact in the recipe; " : "sampling   metropolis in the recipe; ") << how(r, m) << "\n  view       re " << r.view[0] << ", width " << r.view[2]
              << "\n  frame      center " << r.center()[0] << ", " << r.center()[1] << "  longest side " << 2 * r.half() << "  rotation " << r.frame[3] * 57.29578 << " degrees\n  aspect     " << r.aspect << "\n";
    for (auto& c : r.layers)
        std::cout << "  layer      " << c.minimum << " to " << c.maximum << " steps, black " << c.black << ", span " << c.span << ", gamma " << c.gamma
                  << ", color " << c.color[0] << " " << c.color[1] << " " << c.color[2] << "\n";
    for (auto& g : r.regions) {
        std::cout << "  region     ";
        if (g.period) std::cout << "settles into a cycle of " << g.period << ", multiplier below " << g.multiplier;
        else std::cout << "does not escape before step " << g.survives;
        std::cout << ", color " << g.color[0] << " " << g.color[1] << " " << g.color[2] << "\n";
    }
    for (auto& a : r.notes) std::cout << "  note: " << a << "\n";
}

static int run_test(const Recipe* own, const Options& q, int side) {
    Context c(false, "viewer");
    std::string reason;
    auto cpu = cpu_tracer(q.threads);
    std::unique_ptr<Tracer> gpu = choose_tracer(q.mode == Mode::Cpu ? Mode::Auto : q.mode, c, q.threads, reason);
    const bool has_gpu = gpu->is_gpu();
    std::cout << (has_gpu ? "GPU: yes, " + gpu->name() : "GPU: no (" + reason + ")") << "\n" << cpu->name() << "\n\n";
    std::vector<Tracer*> m;
    if (has_gpu && q.mode != Mode::Cpu) m.push_back(gpu.get());
    if (q.mode != Mode::Gpu || !has_gpu) m.push_back(cpu.get());
    Test p(m, side, q.quality, own, q.method);
    ProgressBar bar;
    size_t seen = 0;
    for (bool running = true; running;) {
        bar.put(p.progress(), p.what());
        running = p.advance(.2);
        for (; seen < p.results.size(); seen++) {
            auto& x = p.results[seen];
            bar.clear();
            std::cout << (x.gpu ? "GPU  " : "CPU  ") << x.recipe << ": " << Test::SIDE << " px in " << duration_text(x.seconds)
                      << "; at " << side << " px it would take " << duration_text(x.estimated) << std::endl;
            if (x.picture.rgb.empty()) continue;
            const std::string f = "test-" + std::to_string(seen % simple_recipes().size() + 1) + (x.gpu ? "-gpu.png" : "-cpu.png");
            save_png(f, x.picture);
            std::cout << "     " << f << "\n";
        }
    }
    std::cout << "\nThese are estimates: each recipe takes a different time, mostly depending on how long its orbits are.\n";
    return 0;
}

static int save_photo(const Recipe& r, const std::string& photo, const Options& q, int side) {
    const auto folder = std::filesystem::u8path(photo).parent_path();   // better to know before drawing
    if (!folder.empty() && !std::filesystem::is_directory(folder)) throw Error("there is no folder " + folder.u8string());
    if (q.transparent && !r.by_regions()) throw Error(NO_TRANSPARENCY);
    const auto t0 = std::chrono::steady_clock::now();
    Context c(false, "viewer");
    std::string reason;
    auto t = choose_tracer(q.mode, c, q.threads, reason);
    if (q.mode == Mode::Gpu && !t->is_gpu()) throw Error(reason);
    const auto [w, h] = r.dimensions(side);
    title(r);
    for (auto& a : r.notes) std::cout << "note: " << a << "\n";
    std::cout << w << " x " << h << " px, " << size_text(r, side, q.transparent) << (q.transparent ? ", without a background" : "") << "\n" << (r.by_regions() ? "" : t->name() + (reason.empty() ? "" : " (no GPU: " + reason + ")") + "\n") << how(r, q.method) << std::endl;
    {
        ProgressBar bar;
        Drawing d(*t);
        d.set(r, side, q.quality, q.method);
        while (d.advance(.25)) bar.put(d.progress(), "drawing");
        Painting p = d.painting();
        if (!p.doubt.empty()) bar.clear(), throw Error(p.doubt + ". No photo was saved");        // better no figure than a false one
        bar.put(1, r.by_regions() ? "saving" : "removing grain and saving");
        save_png(photo, p.paint(q.transparent), &r);
    }
    std::cout << photo << "  in " << duration_text(std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count()) << "\n";
    return 0;
}

int run_cli(int n, char** v, int (*window)(const Options&)) {
    const std::string program_name = window ? "viewer" : "viewer-min";
    std::string photo, recipe_copy;
    bool test = false, info_only = false;
    int side = 1200;
    double megapixels = 0;
    Options q;
    try {
        for (int i = 1; i < n; i++) {
            const std::string a = v[i];
            auto value = [&]() -> std::string { if (++i >= n) throw Error(a + " needs a value"); return v[i]; };
            auto real = [&](double lo, double hi) {
                const std::string s = value();
                char* stop = nullptr;
                const double x = std::strtod(s.c_str(), &stop);
                if (s.empty() || *stop || !(x >= lo && x <= hi)) { std::ostringstream m; m << a << " goes from " << lo << " to " << hi; throw Error(m.str()); }
                return x;
            };
            auto whole = [&](int lo, int hi) {
                const double x = real(lo, hi);
                if (x != int(x)) throw Error(a + " is a whole number");
                return int(x);
            };
            if (a == "--left") q.steps.push_back({-real(0, 1000) / 100, 0, 1});
            else if (a == "--right") q.steps.push_back({real(0, 1000) / 100, 0, 1});
            else if (a == "--up") q.steps.push_back({0, -real(0, 1000) / 100, 1});
            else if (a == "--down") q.steps.push_back({0, real(0, 1000) / 100, 1});
            else if (a == "--zoom") q.steps.push_back({0, 0, real(.001, 1000)});
            else if (a == "--save") photo = value();
            else if (a == "--save-recipe") recipe_copy = value();
            else if (a == "--test") test = true;
            else if (a == "--info") info_only = true;
            else if (a == "--size") side = whole(MIN_SIDE, MAX_SIDE);
            else if (a == "--megapixels") megapixels = real(1, MAX_MEGAPIXELS);
            else if (a == "--logo") q.logo = true;
            else if (a == "--transparent") q.transparent = true;
            else if (a == "--fast") q.method = Method::Fast;
            else if (a == "--method") {
                const std::string m = value();
                if (m != "recipe" && m != "exact" && m != "fast") throw Error("--method is recipe, exact or fast");
                q.method = m == "recipe" ? Method::Recipe : m == "exact" ? Method::Exact : Method::Fast;
            }
            else if (a == "--quality") q.quality = whole(1, 500);
            else if (a == "--threads") q.threads = whole(1, 1024);
            else if (a == "--window" && window) {
                const std::string s = value();
                int used = 0;
                if (std::sscanf(s.c_str(), "%5dx%5d%n", &q.width, &q.height, &used) != 2 || size_t(used) != s.size() || q.width < 320 || q.height < 240 || q.width > 16384 || q.height > 16384)
                    throw Error("--window is a size such as 1600x1000, from 320x240 up");
            } else if (a == "--window") throw Error("--window is for viewer: viewer-min has no window");
            else if (a == "--engine") {
                const std::string m = value();
                if (m != "auto" && m != "gpu" && m != "cpu") throw Error("--engine is auto, gpu or cpu");
                q.mode = m == "gpu" ? Mode::Gpu : m == "cpu" ? Mode::Cpu : Mode::Auto;
            } else if (a == "--version") { std::cout << program_name << " " VIEWER_VERSION "\n"; return 0; }
            else if (a == "-h" || a == "--help") { std::cout << help_text(window); return 0; }
            else if (a.size() > 1 && a[0] == '-') throw Error("unknown option " + a + ". See them all with --help");
            else if (q.path.empty()) q.path = a;
            else throw Error("only one recipe can be opened at a time");
        }
        if (q.logo && !q.path.empty()) throw Error("--logo takes the place of the recipe: give one or the other");
        const bool given = q.logo || !q.path.empty();
        const bool headless = !window || info_only || !photo.empty() || !recipe_copy.empty();
        if (!window && n == 1) { std::cout << help_text(false); return 0; }
        if (!given && ((headless && !test) || !q.steps.empty() || !recipe_copy.empty())) throw Error("the recipe is missing. See --help");
        if (!headless && !test) return window(q);

        const Recipe r = given ? reframed(q.logo ? logo_recipe() : Recipe::open(q.path), q.steps) : Recipe{};
        const int limit = r.side_for(MAX_MEGAPIXELS);
        if (megapixels) side = r.side_for(megapixels);
        if (side > limit) throw Error("that photo is over 24 megapixels: with this recipe --size goes up to " + std::to_string(limit));
        if (!recipe_copy.empty()) write_file(recipe_copy, r.to_json().write(2) + "\n"), std::cout << recipe_copy << "\n";
        if (test) return run_test(given ? &r : nullptr, q, side);
        if (info_only) { print_info(r, q.method); return 0; }
        if (photo.empty() && !recipe_copy.empty()) return 0;
        if (photo.empty()) photo = free_name("", (q.logo ? "eidobrot" : std::filesystem::u8path(q.path).stem().u8string()) + "-" + r.code() + "-" + std::to_string(side), ".png");
        return save_photo(r, photo, q, side);
    } catch (const std::exception& e) {
        std::cerr << program_name << ": " << e.what() << "\n";
        return 1;
    }
}

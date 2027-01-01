#include "machine.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>

#include "examples.hpp"

std::unique_ptr<Tracer> choose_tracer(Mode m, const Context& c, int threads, std::string& reason) {
    reason.clear();
    if (m != Mode::Cpu) {
        try {
#ifdef VIEWER_METAL
            (void)c;                                                   // macOS stops at OpenGL 4.1, without compute: it is only for the window
            return metal_tracer();
#else
            if (!c.window || !c.compute) throw Error(c.reason);
            return opengl_tracer(Context::proc, m == Mode::Gpu);
#endif
        } catch (const std::exception& e) { reason = e.what(); }
    }
    return cpu_tracer(threads);
}

Recipe reframed(Recipe r, const std::vector<Reframe>& steps) {
    for (auto& p : steps) r.look(p.x, p.y), r.zoom_at(p.zoom, .5, .5);
    if (!steps.empty()) r.round_frame();
    return r;
}

const std::vector<Recipe>& simple_recipes() {
    static const std::vector<Recipe> r{Recipe::from_text(EXAMPLE_CLASSIC), Recipe::from_text(EXAMPLE_TRICORN)};
    return r;
}

Test::Test(std::vector<Tracer*> m, int l, int q, const Recipe* own, Method how) : side(l), quality(q), method(how), tracers(std::move(m)), recipes(simple_recipes()) {
    if (own) recipes.push_back(*own);
}

std::string Test::what() const {
    if (i >= tracers.size() * recipes.size()) return "Done";
    const Recipe& r = recipes[i % recipes.size()];
    return "Testing " + tracers[i / recipes.size()]->name() + " with " + (r.name.empty() ? r.code() : r.name);
}

double Test::progress() const { return std::min(1., (double(i) + (d ? d->progress() : 0)) / double(tracers.size() * recipes.size())); }

bool Test::advance(double seconds) {
    if (i >= tracers.size() * recipes.size()) return false;
    using Clock = std::chrono::steady_clock;
    const auto t0 = Clock::now();
    auto elapsed = [&] { return std::chrono::duration<double>(Clock::now() - t0).count(); };
    Tracer& t = *tracers[i / recipes.size()];
    const Recipe& r = recipes[i % recipes.size()];
    if (r.by_regions() && t.is_gpu()) return ++i < tracers.size() * recipes.size();      // the GPU has no part in it
    if (!d) { spent = 0; d = std::make_unique<Drawing>(t); d->set(r, SIDE, quality, method); }
    if (d->advance(seconds)) { spent += elapsed(); return true; }
    const double before = elapsed();
    Measurement m{t.name(), r.name.empty() ? r.code() : r.name, t.is_gpu(), d->painting().paint(), 0, 0};
    const double paint = elapsed() - before, fixed = d->reference_seconds();
    m.seconds = spent + elapsed();
    auto pixels = [&](int l) { auto w = r.dimensions(l); return double(w[0]) * w[1]; };
    d->set(r, side, quality, method);                                        // the requested photo: a moment of each layer, at its real size
    m.estimated = fixed + d->time_left(.25) + paint * pixels(side) / pixels(SIDE);
    if (i % recipes.size() >= simple_recipes().size()) m.picture = {};
    results.push_back(std::move(m));
    d.reset();
    return ++i < tracers.size() * recipes.size();
}

std::string duration_text(double s) {
    if (s < 1) return "under 1 s";
    if (s < 90) return std::to_string(int(std::lround(s))) + " s";
    const int m = int(std::lround(s / 60));
    return m < 90 ? std::to_string(m) + " min" : std::to_string(m / 60) + " h " + std::to_string(m % 60) + " min";
}

Recipe logo_recipe() { return Recipe::from_text(EXAMPLE_LOGO); }

std::string size_text(const Recipe& r, int side, bool transparent) {
    const auto [w, h] = r.dimensions(side);
    const double mb = png_size(w, h, transparent) / 1e6;
    const double mp = w * double(h) / 1e6;
    char s[80];
    std::snprintf(s, sizeof s, "%.*f megapixels, %.*f MB", mp < 1 ? 2 : 1, mp, mb < 1 ? 2 : mb < 10 ? 1 : 0, mb);
    return s;
}

std::string free_name(const std::filesystem::path& folder, const std::string& base, const char* extension) {
    for (int i = 1;; i++) {
        const auto p = folder / std::filesystem::u8path(base + (i > 1 ? "-" + std::to_string(i) : "") + extension);
        std::error_code e;
        if (!std::filesystem::exists(p, e)) return p.u8string();
    }
}

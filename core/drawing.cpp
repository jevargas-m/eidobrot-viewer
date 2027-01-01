#include "drawing.hpp"

#include <chrono>
#include <cmath>
#include <functional>
#include <numeric>
#include <random>

#include "parallel.hpp"

namespace {
using Clock = std::chrono::steady_clock;
double since(Clock::time_point t) { return std::chrono::duration<double>(Clock::now() - t).count(); }

constexpr int REF_SIDE = 1024, LONG_SIDE = 2048, QUANTILES = 1000;
// The sampling numbers are the Eidobrot engine's own: they change the figure, not only the grain
constexpr double REF_GOAL = 6e6, REF_PART = .06, DETAIL_PART = .02;
constexpr int SEEDS = 60000;
constexpr int REF_STEPS = 30, LONG_REF_STEPS = 100, PHOTO_STEPS = 50;
constexpr double NARROW = 1, VERY_NARROW = .3, OWN_WINDOW = 2.5;
using Plane = std::vector<float>;

// Gaussian blur with a repeated edge, as in the engine
Plane gauss(const Plane& x, int w, int h, double s) {
    const int r = std::max(1, int(3 * s));
    std::vector<float> k(size_t(2 * r + 1));
    float total = 0;
    for (int i = -r; i <= r; i++) total += k[size_t(i + r)] = float(std::exp(-.5 * (i / s) * (i / s)));
    for (float& v : k) v /= total;
    Plane y(x.size()), z(x.size());
    parallel_chunks(size_t(h), 16, [&](size_t a, size_t b) {
        std::vector<float> row(size_t(w + 2 * r));
        for (size_t j = a; j < b; j++) {
            const float* p = &x[j * size_t(w)];
            for (int i = 0; i < w + 2 * r; i++) row[size_t(i)] = p[std::clamp(i - r, 0, w - 1)];
            float* q = &y[j * size_t(w)];
            std::fill(q, q + w, 0.f);
            for (int n = 0; n <= 2 * r; n++) { const float c = k[size_t(n)], *f = &row[size_t(n)]; for (int i = 0; i < w; i++) q[i] += c * f[i]; }
        }
    });
    parallel_chunks(size_t(h), 16, [&](size_t a, size_t b) {
        for (size_t j = a; j < b; j++) {
            float* q = &z[j * size_t(w)];
            std::fill(q, q + w, 0.f);
            for (int n = -r; n <= r; n++) { const float c = k[size_t(n + r)], *f = &y[size_t(std::clamp(int(j) + n, 0, h - 1)) * size_t(w)]; for (int i = 0; i < w; i++) q[i] += c * f[i]; }
        }
    });
    return z;
}

void each_chunk(size_t n, const std::function<void(size_t, size_t)>& f) { parallel_chunks(n, 1 << 16, f); }

// Two independent halves -> their mean without the grain: at each scale it removes only what noise explains
Plane remove_grain(const Plane& a, const Plane& b, int w, int h) {
    const size_t n = a.size();
    const double sigma[] = {.6, 1.2, 2.4, 4.8, 9.6};
    Plane x(n), v(n), result(n, 0.f);
    each_chunk(n, [&](size_t i, size_t j) { for (; i < j; i++) x[i] = .5f * (a[i] + b[i]), v[i] = .25f * (a[i] - b[i]) * (a[i] - b[i]); });
    const Plane var = gauss(v, w, h, 4);
    Plane impulse(129 * 129, 0.f);
    impulse[64 * 129 + 64] = 1;
    Plane low = gauss(x, w, h, sigma[0]), low_kernel = gauss(impulse, 129, 129, sigma[0]);
    for (int e = 1; e < 5; e++) {
        const double s0 = sigma[e - 1], d = std::sqrt(sigma[e] * sigma[e] - s0 * s0);
        Plane next_low = gauss(low, w, h, d), next_kernel = gauss(low_kernel, 129, 129, d);
        double c = 0;
        for (size_t i = 0; i < next_kernel.size(); i++) c += double(low_kernel[i] - next_kernel[i]) * (low_kernel[i] - next_kernel[i]);
        each_chunk(n, [&](size_t i, size_t j) { for (; i < j; i++) { x[i] = low[i] - next_low[i]; v[i] = x[i] * x[i]; } });
        const Plane energy = gauss(v, w, h, 1.5 * s0);
        const float k = float(1.5 * c);
        each_chunk(n, [&](size_t i, size_t j) { for (; i < j; i++) result[i] += x[i] * std::clamp(1 - k * var[i] / std::max(energy[i], 1e-30f), 0.f, 1.f); });
        low = std::move(next_low), low_kernel = std::move(next_kernel);
    }
    each_chunk(n, [&](size_t i, size_t j) { for (; i < j; i++) result[i] = std::max(0.f, result[i] + low[i]); });
    return result;
}

// The window where the engine looks for a photo's orbits: square and centered on the axis, or just around the frame if that is far from it
Window window_for(const Canvas& c) {
    const double m = c.half / std::max(c.width, c.height), ca = std::abs(std::cos(c.rotation)), sa = std::abs(std::sin(c.rotation));
    const double im = m * (c.width * ca + c.height * sa), re = m * (c.width * sa + c.height * ca);      // half extent of the rotated canvas
    const double centered = 2 * std::max(std::abs(c.im) + im, re) * 1.03, own = 2 * std::max(im, re) * 1.03;
    return centered > OWN_WINDOW * own ? Window{c.re, c.im, own} : Window{c.re, 0, centered};
}

float at_quantile(const std::vector<float>& q, double v) {
    double x = std::clamp(v, 0., 1.) * (QUANTILES - 1);
    size_t i = std::min(size_t(x), size_t(QUANTILES - 2));
    return float(q[i] + (q[i + 1] - q[i]) * (x - double(i)));
}
}  // namespace

// ------------------------------------------------------------------ orbits
void Drawing::release() {
    for (auto& g : ranges)
        for (Map* m : {&g.ref, &g.detail}) if (m->id) t.close(m->id);
    ranges.clear();
}

void Drawing::set(const Recipe& fresh, int side, int samples, Method asked) {
    release();
    r = fresh;
    method = r.exact ? Method::Exact : asked;
    const bool exact = method == Method::Exact, as_recipe = method == Method::Recipe;
    stage = 0, turn = 0, ref_seconds = spent = 0;
    if (r.by_regions()) { regions.set(r, std::clamp(side, MIN_SIDE, MAX_SIDE), samples); return; }
    auto [w, h] = r.dimensions(std::clamp(side, MIN_SIDE, MAX_SIDE));
    const Canvas photo{r.center()[0], r.center()[1], r.half(), r.frame[3], w, h};
    const auto& f = r.formula;
    const bool repeats = as_recipe || (r.view[2] < NARROW && !exact);  // the chains of the engine's maps, over the whole view: their mark is part of the figure
    const Window whole_view{r.view[0], r.view[1], r.view[2]}, its_window = repeats ? whole_view : window_for(photo);
    const Start usual = as_recipe ? Start::Engine : exact ? Start::Exact : Start::Loose;
    for (auto& c : r.layers) {
        if (std::any_of(ranges.begin(), ranges.end(), [&](auto& g) { return g.minimum == c.minimum && g.maximum == c.maximum; })) continue;
        Range g{c.minimum, c.maximum, {}};
        g.key = std::to_string(f.type) + "/" + std::to_string(f.power) + "/" + std::to_string(f.julia) + "/" + std::to_string(f.c) + "/" + std::to_string(c.minimum) + "/" + std::to_string(c.maximum);
        g.ref.o = g.detail.o = {f, c.minimum, c.maximum};
        const bool long_orbits = c.maximum >= 5000;                          // the engine makes a single map of these, over the full view
        g.ref.v = long_orbits ? Window{-.5, 0, 3} : whole_view;
        g.ref.steps = long_orbits ? LONG_REF_STEPS : REF_STEPS;
        // The engine drew its 50 to 5000 map of z^2 + c by picking points evenly, not with chains: the true density
        const bool even = as_recipe && long_orbits && f.is_classic();
        g.ref.start = even ? Start::Exact : usual;
        // A long orbit leaves many more visits: fewer orbits give an equally clean map
        const double fewer = std::clamp(8. / std::max(1, c.minimum), .12, 1.);
        const int L = long_orbits ? LONG_SIDE : REF_SIDE;
        g.ref.c = {g.ref.v.re, g.ref.v.im, g.ref.v.width / 2, 0, L, L};
        g.ref.goal = REF_GOAL * fewer;
        g.detail.c = photo;
        g.detail.v = even ? window_for(photo) : as_recipe ? g.ref.v : its_window;
        g.detail.steps = as_recipe ? g.ref.steps : repeats && !long_orbits ? REF_STEPS : PHOTO_STEPS;
        g.detail.start = even ? Start::Exact : usual == Start::Loose && !repeats && its_window.width < VERY_NARROW ? Start::Exact : usual;
        const double side = std::max(w, h) * g.detail.v.width / (2 * photo.half);     // the chains work for the whole window
        g.detail.goal = fewer * std::max(1, samples) * std::min(side * side, 8. * double(photo.pixels()));
        ranges.push_back(std::move(g));
    }
}

std::string Drawing::ref_key(const Range& g) const { return g.key + "@" + std::to_string(r.view[0]) + "," + std::to_string(r.view[2]) + "/" + std::to_string(int(method)); }

// Where exact chains start: points from the whole plane and from the window, picked by the weight each one must carry
std::vector<Point> Drawing::make_seeds(const Map& m) {
    const size_t N = 1 << 19;                                          // of each kind, in each round
    const double box = m.o.formula.box();
    std::mt19937_64 rng(1);
    auto u = [&] { return double(rng() >> 11) * 0x1p-53 - .5; };
    std::vector<Point> p(2 * N), good, result;
    std::vector<double> upto;
    std::vector<float> f;
    double total = 0, total2 = 0;
    for (int round = 0; round < 30 && (total2 == 0 || total * total / total2 < SEEDS); round++) {
        for (size_t i = 0; i < N; i++) p[i] = {float(u() * box), float(u() * box)};
        for (size_t i = N; i < 2 * N; i++) p[i] = {float(m.v.re + u() * m.v.width), float(m.v.im + u() * m.v.width)};
        t.visits(m.o, m.v, p, f);
        for (size_t i = 0; i < p.size(); i++) {
            if (f[i] <= 0) continue;
            const double w = f[i] / (1 / (box * box) + (m.v.contains(p[i].x, p[i].y) ? 1 / (m.v.width * m.v.width) : 0));
            total += w, total2 += w * w;
            good.push_back(p[i]), upto.push_back(total);
        }
    }
    for (size_t i = 0, j = 0; !good.empty() && i < size_t(SEEDS); i++) {
        while (j + 1 < good.size() && upto[j] < (double(i) + .5) / SEEDS * total) j++;
        result.push_back(good[j]);
    }
    return result;
}

// Where the chains of the engine's maps start: points of the whole plane and then of the window, round by round, keeping the first ones that
// suffice. They nearly always come from the plane. It is init_chains in the engine
std::vector<Point> Drawing::engine_seeds(const Map& m) {
    const size_t N = 1 << 19;
    const double box = m.o.formula.box(), scale = 2e6 / double(N), enough = m.o.maximum >= 5000 ? 4e5 : 2e5;
    std::mt19937_64 rng(1);
    auto u = [&] { return double(rng() >> 11) * 0x1p-53 - .5; };
    std::vector<Point> p(2 * N), from[2], result;
    std::vector<float> f;
    double found[2] = {}, takes[2] = {};
    for (int round = 0; round < 20 && found[0] + found[1] == 0; round++) {
        for (size_t i = 0; i < N; i++) p[i] = {float(u() * box), float(u() * box)};
        for (size_t i = N; i < 2 * N; i++) p[i] = {float(m.v.re + u() * m.v.width), float(m.v.im + u() * m.v.width)};
        t.visits(m.o, m.v, p, f);
        for (size_t i = 0; i < p.size(); i++) if (f[i] > 0) from[i >= N].push_back(p[i]), found[i >= N] += scale;
    }
    if (found[0] + found[1] == 0) return result;
    for (int round = 0; round < 20 && takes[0] + takes[1] < enough; round++)
        for (int k : {0, 1}) takes[k] += std::min(found[k], enough - takes[0] - takes[1]);
    const size_t of_plane = size_t(SEEDS * takes[0] / (takes[0] + takes[1]));
    for (size_t i = 0; i < size_t(SEEDS); i++) { const auto& q = from[i >= of_plane]; result.push_back(q[(i < of_plane ? i : i - of_plane) % q.size()]); }
    return result;
}

void Drawing::prepare(Map& m) {
    std::vector<Point> s;
    if (m.start != Start::Loose && (s = m.start == Start::Exact ? make_seeds(m) : engine_seeds(m)).empty()) m.empty = true;          // no orbit in this range passes through here
    else m.id = t.open(m.o, m.c, m.v, m.steps, s);
}

// A stretch of orbits for one map. true if it reached that part of its goal
bool Drawing::step(Map& m, double part, double seconds) {
    if (m.empty) return true;
    double n = missing(m, part);
    if (n <= 0) return true;
    int k = m.done[1] < m.done[0];
    if (n >= 2 && m.done[0] == m.done[1]) n /= 2;                  // keep the two halves even
    const bool first = m.done[0] == 0;
    const auto t0 = Clock::now();
    const double ran = double(t.run(m.id, k, uint64_t(std::ceil(n)), seconds));
    m.done[k] += ran;
    spent += since(t0);
    m.cost = since(t0) / ran;
    if (first) {                                                     // if nothing landed here, the layer stays empty and the search stops
        Plane v;
        t.read(m.id, 0, v);
        if ((m.empty = std::all_of(v.begin(), v.end(), [](float x) { return x == 0; }))) return true;
    }
    return missing(m, part) <= 0 && m.done[0] > 0 && m.done[1] > 0;
}

// Stages: 0, a rough whole view; 1, a first image; 2, the finished whole view; 3, the finished image
bool Drawing::advance(double seconds) {
    if (r.by_regions()) return regions.advance(seconds);
    const auto t0 = Clock::now();
    do {
        if (ready() || ranges.empty()) return false;
        Range& g = ranges[turn];
        bool reached;
        const auto t1 = Clock::now();
        if (stage % 2 == 0) {
            const std::string k = ref_key(g);
            reached = references.count(k) > 0;
            if (!reached) {
                if (!g.ref.id && !g.ref.empty) prepare(g.ref);
                reached = step(g.ref, stage ? 1 : REF_PART, std::max(.005, seconds - since(t0)));
                if (reached && stage == 2) {
                    references[k] = make_reference(g);
                    if (g.ref.id) t.close(g.ref.id);
                    g.ref.id = 0;
                }
            }
        } else {
            if (!g.detail.id && !g.detail.empty) prepare(g.detail);
            reached = step(g.detail, stage == 1 ? DETAIL_PART : 1, std::max(.005, seconds - since(t0)));
        }
        if (stage % 2 == 0) ref_seconds += since(t1);
        if (reached && ++turn == ranges.size()) turn = 0, stage++;
    } while (since(t0) < seconds);
    return !ready();
}

// Time spent against time left, both in seconds: each map tells how long one of its orbits takes
double Drawing::progress() const {
    if (ready()) return 1;
    if (r.by_regions()) return regions.progress();
    auto weight = [](const Range& g) { return 1 + .02 * std::min(g.minimum, 100); };        // for those not timed yet: long orbits cost more
    double left = 0, known = 0, timed = 0;
    for (int pass = 0; pass < 2; pass++)
        for (auto& g : ranges)
            for (const Map* m : {&g.ref, &g.detail}) {
                if (m->empty || (m == &g.ref && references.count(ref_key(g)))) continue;
                if (pass) left += missing(*m) * (m->cost > 0 ? m->cost : timed > 0 ? known / timed * weight(g) : 1);
                else if (m->cost > 0) known += m->cost / weight(g), timed++;
            }
    return spent > 0 ? std::min(.99, spent / (spent + left)) : 0;
}

double Drawing::time_left(double test) {
    if (r.by_regions()) return regions.time_left(test);
    double s = 0;
    for (auto& g : ranges) {
        const auto t0 = Clock::now();
        if (!g.detail.id && !g.detail.empty) prepare(g.detail);
        s += since(t0);
        if (g.detail.empty) continue;
        for (int pass = 0; pass < 2; pass++) {                             // the first pass warms up: the GPU does not know yet how much to dispatch at once
            const auto t1 = Clock::now();
            const uint64_t n = t.run(g.detail.id, 0, uint64_t(1) << 40, pass ? test : test / 2);
            if (pass) s += since(t1) / double(n) * g.detail.goal;
        }
    }
    return s;
}

// ------------------------------------------------------------------ tones
// The whole view of one range and its 1000 quantiles, with the same blurs as the engine's maps
Drawing::Reference Drawing::make_reference(Range& g) {
    const size_t L = REF_SIDE;
    Reference f{Plane(L * L, 0.f), Plane(QUANTILES, 0.f)};
    if (g.ref.empty || !g.ref.id) return f;
    Plane a, b;
    t.read(g.ref.id, 0, a), t.read(g.ref.id, 1, b);
    double total = 0;
    for (size_t i = 0; i < a.size(); i++) total += a[i] += b[i];
    for (float& x : a) x *= float(double(a.size()) / total);           // no scale of its own: make the mean 1
    if (g.ref.c.width != REF_SIDE) {                                   // from the full view to the recipe's view
        const int G = g.ref.c.width;
        auto sample = [&](int y, int x) { return x < 0 || y < 0 || x >= G || y >= G ? 0.f : a[size_t(y) * size_t(G) + size_t(x)]; };
        auto at = [&](size_t i, double center, double middle) { return ((center + ((double(i) + .5) / REF_SIDE - .5) * r.view[2] - middle) / g.ref.v.width + .5) * G - .5; };
        for (size_t y = 0; y < L; y++)
            for (size_t x = 0; x < L; x++) {
                const double px = at(x, r.view[1], g.ref.v.im), py = at(y, r.view[0], g.ref.v.re);
                const int ix = int(std::floor(px)), iy = int(std::floor(py));
                const float fx = float(px - ix), fy = float(py - iy);
                f.map[y * L + x] = (sample(iy, ix) * (1 - fx) + sample(iy, ix + 1) * fx) * (1 - fy) + (sample(iy + 1, ix) * (1 - fx) + sample(iy + 1, ix + 1) * fx) * fy;
            }
        a = std::move(f.map);
    }
    a = gauss(a, REF_SIDE, REF_SIDE, .8);
    if (g.maximum >= 200) a = gauss(a, REF_SIDE, REF_SIDE, g.maximum < 1000 ? 1.2 : 1.9);
    Plane s;
    for (size_t i = 0; i < a.size(); i += 3) s.push_back(a[i]);
    std::sort(s.begin(), s.end());
    for (size_t i = 0; i < QUANTILES; i++) f.quantiles[i] = s[i * (s.size() - 1) / (QUANTILES - 1)];
    f.map = std::move(a);
    return f;
}

// Mean density of the reference inside the photo. A histogram has no scale of its own: it takes it from here
double Drawing::mean(const Reference& f, const Canvas& c) const {
    const int N = 400, L = REF_SIDE;
    const double side = std::max(c.width, c.height), ca = std::cos(c.rotation), sa = std::sin(c.rotation);
    const int nx = std::max(1, int(N * c.width / side)), ny = std::max(1, int(N * c.height / side));
    double total = 0;
    for (int j = 0; j < ny; j++)
        for (int i = 0; i < nx; i++) {
            const double gx = ((i + .5) / nx * 2 - 1) * c.width / side * c.half, gy = ((j + .5) / ny * 2 - 1) * c.height / side * c.half;
            const double px = std::clamp(((c.im + gx * ca - gy * sa - r.view[1]) / r.view[2] + .5) * L - .5, 0., L - 1.001);
            const double py = std::clamp(((c.re + gx * sa + gy * ca - r.view[0]) / r.view[2] + .5) * L - .5, 0., L - 1.001);
            const int ix = int(px), iy = int(py);
            const double fx = px - ix, fy = py - iy;
            const float* q = &f.map[size_t(iy) * L + size_t(ix)];
            total += (q[0] * (1 - fx) + q[1] * fx) * (1 - fy) + (q[L] * (1 - fx) + q[L + 1] * fx) * fy;
        }
    return total / nx / ny;
}

Painting Drawing::painting() {
    Painting p;
    if (r.by_regions()) {
        p.width = regions.size()[0], p.height = regions.size()[1];
        for (size_t i = 0; i < 3; i++) p.background[i] = float(r.background[i]);
        p.flat = regions.pixels(), p.coverage = regions.coverage(), p.fine = ready();
        return p;
    }
    if (ranges.empty()) return p;
    const Canvas& photo = ranges[0].detail.c;
    p.width = photo.width, p.height = photo.height;
    p.fine = ready();
    for (size_t i = 0; i < 3; i++) p.background[i] = float(r.background[i]);
    std::vector<Plane> qs;
    for (auto& g : ranges) {
        auto it = references.find(ref_key(g));
        const Reference fresh = it == references.end() ? make_reference(g) : Reference{};
        const Reference& f = it == references.end() ? fresh : it->second;
        qs.push_back(f.quantiles);
        Painting::Map m;
        const double target = mean(f, photo);
        for (int k : {0, 1}) {
            Plane& v = k ? m.b : m.a;
            if (g.detail.empty || !g.detail.id || g.detail.done[k] <= 0) { v.assign(photo.pixels(), 0.f); continue; }
            t.read(g.detail.id, k, v);
        }
        const double n0 = g.detail.done[0], n1 = g.detail.done[1];
        double total = 0;
        for (float x : m.a) total += x;
        for (float x : m.b) total += x;
        if (total > 0)
            for (int k : {0, 1}) {
                Plane& v = k ? m.b : m.a;
                const float e = float(target * double(v.size()) / total * (n0 + n1) / (k ? n1 : n0));
                each_chunk(v.size(), [&](size_t i, size_t j) { for (; i < j; i++) v[i] *= e; });
            }
        p.maps.push_back(std::move(m));
    }
    for (auto& c : r.layers) {
        size_t i = 0;
        while (ranges[i].minimum != c.minimum || ranges[i].maximum != c.maximum) i++;
        const auto& q = qs[i];
        const float eps = 1e-9f * std::max(1e-20f, std::accumulate(q.begin(), q.end(), 0.f) / QUANTILES);
        const float lo = at_quantile(q, c.black), hi = std::max(at_quantile(q, c.black + (1 - c.black) * c.span), lo * 1.25f) + eps;
        p.tones.push_back({i, lo, hi, float(c.gamma), {float(c.color[0]), float(c.color[1]), float(c.color[2])}});
    }
    return p;
}

Picture Painting::paint(bool transparent) {
    Picture im{width, height, {}, {}};
    const size_t n = size_t(width) * size_t(height);
    if (!n) return im;
    if (transparent) {                                                 // take the background out of the edges, or they would keep a rim of its color
        if (coverage.size() != n) throw Error(NO_TRANSPARENCY);
        im.alpha.resize(n);
        each_chunk(n, [&](size_t i, size_t j) {
            for (; i < j; i++) {
                const float a = coverage[i];
                im.alpha[i] = (unsigned char)(a * 255 + .5f);
                if (a > 0) for (size_t c = 0; c < 3; c++) flat[i][c] = (flat[i][c] - (1 - a) * background[c]) / a;
            }
        });
    }
    std::vector<std::array<float, 3>> x = flat.empty() ? std::vector<std::array<float, 3>>(n, background) : std::move(flat);
    for (size_t k = 0; k < maps.size(); k++) {
        Map& m = maps[k];
        Plane d;
        if (fine) d = remove_grain(m.a, m.b, width, height);
        else {                                                         // unfinished: blur just enough to gather about 400 visits
            double noise = 0, total = 0;
            for (size_t i = 0; i < n; i++) noise += .25 * (m.a[i] - m.b[i]) * (m.a[i] - m.b[i]), total += m.a[i] = .5f * (m.a[i] + m.b[i]);
            const double visits = noise > 0 ? total * total / noise / double(n) : 1e9;       // per pixel: in a count, the variance equals the mean
            const double s = std::sqrt(400 / (12.57 * visits));
            d = s > .35 ? gauss(m.a, width, height, std::min(s, 12.)) : std::move(m.a);
        }
        m = {};
        for (auto& t : tones) {
            if (t.map != k) continue;
            const float e = 1 / (t.hi - t.lo);
            each_chunk(n, [&](size_t i, size_t j) {
                for (; i < j; i++) {
                    const float v = std::pow(std::clamp((d[i] - t.lo) * e, 1e-4f, 1.f), t.gamma);
                    for (size_t c = 0; c < 3; c++) x[i][c] += v * t.color[c];
                }
            });
        }
    }
    im.rgb.resize(n * 3);
    const bool noise = !maps.empty();                                  // flat colors come out exact
    each_chunk(n, [&](size_t i, size_t j) {
        uint32_t rng = uint32_t(i) * 2654435761u + 1;                   // half a level of noise: no banding in gradients
        for (; i < j; i++)
            for (size_t c = 0; c < 3; c++) {
                rng ^= rng << 13, rng ^= rng >> 17, rng ^= rng << 5;
                im.rgb[i * 3 + c] = (unsigned char)std::clamp(x[i][c] * 255 + (noise ? float(rng >> 8) * 0x1p-24f : .5f), 0.f, 255.f);
            }
    });
    return im;
}

// ------------------------------------------------------------------ PNG, uncompressed: no library needed
double png_size(int width, int height, bool transparent) {
    const double raw = (width * (transparent ? 4. : 3.) + 1) * height;
    return raw + 5 * std::ceil(raw / 65535) + 1500;                // the 65535-byte blocks and, roughly, the recipe
}

void save_png(const std::string& path, const Picture& im, const Recipe* r) {
    static const auto table = [] {
        std::array<uint32_t, 256> t{};
        for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ c >> 1 : c >> 1; t[i] = c; }
        return t;
    }();
    auto be = [](uint32_t v) { return std::string{char(v >> 24), char(v >> 16), char(v >> 8), char(v)}; };
    std::string s = "\x89PNG\r\n\x1a\n";
    auto chunk = [&](const std::string& type, const std::string& d) {
        uint32_t c = ~0u;
        for (const std::string* p : {&type, &d}) for (char x : *p) c = table[(c ^ (unsigned char)x) & 255] ^ c >> 8;
        s += be(uint32_t(d.size())) + type + d + be(~c);
    };
    chunk("IHDR", be(uint32_t(im.width)) + be(uint32_t(im.height)) + std::string(im.alpha.empty() ? "\x08\x02\0\0\0" : "\x08\x06\0\0\0", 5));
    if (r) chunk("iTXt", std::string("eidobrot\0\0\0\0\0", 13) + r->to_json().write());
    std::string raw;
    const size_t row = size_t(im.width) * 3;
    for (size_t y = 0; y < size_t(im.height); y++) {
        raw += '\0';
        if (im.alpha.empty()) { raw.append(reinterpret_cast<const char*>(&im.rgb[y * row]), row); continue; }
        for (size_t i = y * size_t(im.width); i < (y + 1) * size_t(im.width); i++) raw.append(reinterpret_cast<const char*>(&im.rgb[i * 3]), 3), raw += char(im.alpha[i]);
    }
    std::string z = "\x78\x01";
    for (size_t i = 0; i < raw.size(); i += 65535) {
        const size_t n = std::min<size_t>(65535, raw.size() - i);
        z += char(i + n == raw.size());
        z += {char(n), char(n >> 8), char(~n), char(~n >> 8)};
        z.append(raw, i, n);
    }
    uint32_t a = 1, b = 0;
    for (char c : raw) a = (a + (unsigned char)c) % 65521, b = (b + a) % 65521;
    chunk("IDAT", z + be(b << 16 | a));
    chunk("IEND", "");
    write_file(path, s);
}

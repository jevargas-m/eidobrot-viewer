#include "regions.hpp"

#include <algorithm>
#include <cmath>

#include "parallel.hpp"

namespace {
using Clock = std::chrono::steady_clock;
double since(Clock::time_point t) { return std::chrono::duration<double>(Clock::now() - t).count(); }

struct Z { double x = 0, y = 0; };
Z times(Z a, Z b) { return {a.x * b.x - a.y * b.y, a.x * b.y + a.y * b.x}; }
double norm(Z a) { return a.x * a.x + a.y * a.y; }
Z power(Z z, int n) { Z o = z; while (--n > 0) o = times(o, z); return o; }
Z next(Z z, Z c, int n) { const Z p = n == 2 ? times(z, z) : power(z, n); return {p.x + c.x, p.y + c.y}; }

// Newton from z on f^q(w) = w. true if it lands on a cycle that attracts
bool settle(Z z, Z c, int n, int q, Fate& f) {
    Z w = z, d;
    bool still = false;
    for (int i = 0; i < 40 && !still; i++) {
        Z v = w;
        d = {1, 0};
        for (int k = 0; k < q; k++) {
            const Z e = n == 2 ? v : power(v, n - 1);
            d = times(d, {n * e.x, n * e.y});
            v = next(v, c, n);
        }
        const Z g{v.x - w.x, v.y - w.y}, h{d.x - 1, d.y};
        const double m = norm(h);
        if (!(m > 1e-24) || !(norm(w) < 16)) return false;
        const Z s{(g.x * h.x + g.y * h.y) / m, (g.y * h.x - g.x * h.y) / m};
        w = {w.x - s.x, w.y - s.y};
        still = norm(s) < 1e-24;
    }
    if (!still || !(norm(d) < 1)) return false;
    f.period = q, f.multiplier = std::sqrt(norm(d));
    Z v = w;                                                           // the same cycle, found at a multiple of its period
    for (int k = 1; k < q; k++) {
        v = next(v, c, n);
        if (q % k == 0 && norm({v.x - w.x, v.y - w.y}) < 1e-16) { f.multiplier = std::pow(f.multiplier, double(k) / q), f.period = k; break; }
    }
    return true;
}
}  // namespace

// With one critical point, which is where every orbit starts here, there is at most one cycle that attracts, and that orbit goes to it. So finding
// one settles the matter, and it is enough to look for it a few times along the way
Fate fate_of(int n, double re, double im, int steps, int longest_period) {
    const Z c{re, im};
    Fate f;
    Z z;
    const int last = longest_period ? std::max(steps, 4000) : steps;
    int look = 60;
    for (int i = 0; i < last; i++) {
        z = next(z, c, n);
        if (norm(z) > 4) { f.escape = i; return f; }
        if (longest_period && i + 1 == look) {
            look *= 4;
            for (int q = 1; q <= longest_period; q++) if (settle(z, c, n, q, f)) return f;
        }
    }
    return f;
}

void RegionDrawing::set(const Recipe& fresh, int side, int samples) {
    r = fresh;
    const auto d = r.dimensions(side);
    width = d[0], height = d[1], row = 0, steps = longest_period = 0;
    grid = std::clamp(int(std::lround(std::sqrt(samples))), 1, 22);
    for (auto& g : r.regions) steps = std::max(steps, g.survives), longest_period = std::max(longest_period, g.period);
    sum.assign(size_t(width) * size_t(height), {}), covered.assign(sum.size(), 0);
}

void RegionDrawing::draw(size_t from, size_t to) {
    parallel_chunks(to - from, 1, [&](size_t a, size_t b) {
        for (size_t k = from + a; k < from + b; k++) {
            const size_t pass = k / size_t(height), y = k % size_t(height), cells = size_t(grid) * size_t(grid);
            // The passes walk the grid with a stride that has no factor in common with it, so the first ones are already spread out
            size_t stride = cells * 5 / 8 + 1;
            auto shared = [](size_t p, size_t q) { while (q) { const size_t s = p % q; p = q, q = s; } return p; };
            while (shared(stride, cells) != 1) stride++;
            const size_t cell = (pass * stride + cells / 2) % cells;
            const double ox = (double(cell % size_t(grid)) + .5) / grid, oy = (double(cell / size_t(grid)) + .5) / grid;
            for (size_t x = 0; x < size_t(width); x++) {
                const auto p = r.plane((double(x) + ox) / width, (double(y) + oy) / height);
                const Fate f = fate_of(r.formula.power, p[0], p[1], steps, longest_period);
                const std::array<double, 3>* color = &r.background;
                for (auto& g : r.regions)
                    if (g.period ? f.period == g.period && f.multiplier < g.multiplier : f.escape < 0 || f.escape >= g.survives) color = &g.color;
                auto& s = sum[y * size_t(width) + x];
                for (size_t i = 0; i < 3; i++) s[i] += float((*color)[i]);
                covered[y * size_t(width) + x] += color != &r.background;
            }
        }
    });
}

bool RegionDrawing::advance(double seconds) {
    const auto t0 = Clock::now();
    const size_t few = size_t(hardware_threads()) * 4;
    while (!ready()) {
        const size_t to = std::min(rows(), row + few);
        draw(row, to);
        row = to;
        if (since(t0) >= seconds) break;
    }
    return !ready();
}

double RegionDrawing::time_left(double test) {
    const auto t0 = Clock::now();
    const size_t few = size_t(hardware_threads()) * 2;                   // rows from all over the photo: some cost much more than others
    size_t done = 0;
    for (int i = 0; i < 16 && (i < 4 || since(t0) < test); i++) {
        const size_t from = std::min(size_t(height) * size_t(i * 7 % 16) / 16, size_t(height) - std::min(few, size_t(height)));
        draw(from, std::min(from + few, size_t(height)));
        done += std::min(few, size_t(height));
    }
    const double s = since(t0) / double(done) * double(rows());
    sum.assign(sum.size(), {}), covered.assign(sum.size(), 0), row = 0;
    return s;
}

std::vector<std::array<float, 3>> RegionDrawing::pixels() const {
    auto o = sum;
    if (!height) return o;
    for (size_t y = 0; y < size_t(height); y++) {
        const size_t n = samples_in(y);
        for (size_t x = 0; n && x < size_t(width); x++) for (float& v : o[y * size_t(width) + x]) v /= float(n);
    }
    return o;
}

std::vector<float> RegionDrawing::coverage() const {
    auto o = covered;
    for (size_t i = 0; i < o.size(); i++) o[i] /= float(std::max<size_t>(1, samples_in(i / size_t(width))));
    return o;
}

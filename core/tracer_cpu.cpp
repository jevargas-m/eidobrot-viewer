// Orbits on the CPU, with all its threads.
#include <chrono>
#include <cmath>
#include <map>

#include "parallel.hpp"
#include "tracer.hpp"

namespace {
using Clock = std::chrono::steady_clock;

struct Random {                                                          // splitmix64
    uint64_t s;
    uint64_t next() { uint64_t z = (s += 0x9E3779B97F4A7C15u); z = (z ^ z >> 30) * 0xBF58476D1CE4E5B9u; z = (z ^ z >> 27) * 0x94D049BB133111EBu; return z ^ z >> 31; }
    double u() { return double(next() >> 11) * 0x1p-53; }
};

struct Lens {                                                         // from the plane to a canvas's pixels
    double re, im, a, b, x0, y0;
    int width, height;
    explicit Lens(const Canvas& c) : re(c.re), im(c.im), x0(c.width / 2.), y0(c.height / 2.), width(c.width), height(c.height) {
        double k = std::max(c.width, c.height) / 2. / c.half;
        a = std::cos(c.rotation) * k, b = std::sin(c.rotation) * k;
    }
    // The imaginary axis runs across and the real one down, as everywhere in the format
    int64_t pixel(double x, double y) const {
        double dx = x - re, dy = y - im, px = dy * a + dx * b + x0, py = dx * a - dy * b + y0;
        return px >= 0 && py >= 0 && px < width && py < height ? int64_t(py) * width + int64_t(px) : -1;
    }
};

struct Z { double x, y; };

template <bool CLASSIC> struct Iteration {
    Formula f;
    double rest = 1 - f.julia;
    Z constant(Z p) const { return CLASSIC ? p : Z{p.x * rest + f.c, p.y * rest}; }
    Z start(Z p) const { return CLASSIC ? Z{0, 0} : Z{p.x * f.julia, p.y * f.julia}; }
    bool never_escapes(Z z, Z c) const {                               // known not to escape without walking it
        double y2 = c.y * c.y;
        if (!CLASSIC) return c.x * c.x + y2 <= .0625 && z.x * z.x + z.y * z.y <= .25;
        double a = c.x - .25, q = a * a + y2;
        return q * (q + a) <= .25 * y2 || (c.x + 1) * (c.x + 1) + y2 <= .0625;
    }
    Z step(Z z, Z c) const {
        if (CLASSIC) return {z.x * z.x - z.y * z.y + c.x, 2 * z.x * z.y + c.y};
        if (f.type == Formula::Tricorn) z.y = -z.y;
        Z w{z.x * z.x - z.y * z.y, 2 * z.x * z.y};
        for (int e = 2; e < f.power; e++) w = {w.x * z.x - w.y * z.y, w.y * z.x + w.x * z.y};
        if (f.type == Formula::Celtic) w.x = std::abs(w.x);
        return {w.x + c.x, w.y + c.y};
    }
    // Leaves the orbit's visits from p in `v` and returns how many, or -1 if it does not escape in [mn, mx) steps
    int walk(Z p, int mn, int mx, Z* v) const {
        const Z c = constant(p);
        Z z = start(p), mark = z;
        if (never_escapes(z, c)) return -1;
        for (int j = 0, next_mark = 16; j < mx; j++) {
            z = step(z, c);
            if (z.x * z.x + z.y * z.y > 4) return j >= mn ? j : -1;
            v[j] = z;
            if (z.x == mark.x && z.y == mark.y) return -1;           // back at the same point: it never leaves
            if (j == next_mark) mark = z, next_mark *= 2;
        }
        return -1;
    }
};

Z to_z(Point p) { return {p.x, p.y}; }

struct Job {
    Orbits o;
    Canvas c;
    Window v;
    int steps = 0;
    std::vector<Point> seeds;
    std::vector<float> sum[2];
    uint64_t batches = 0;
};

class Cpu : public Tracer {
    int threads;
    std::map<int, Job> jobs;
    int last_id = 0;
    std::unique_ptr<std::atomic<uint32_t>[]> scratch;                 // sums of one pass, in integers: all threads fit in a single map
    size_t capacity = 0;

    void deposit(const Lens& l, const Z* v, int n, uint32_t w, bool mirrored) {
        for (int j = 0; w && j < n; j++) {
            int64_t a = l.pixel(v[j].x, v[j].y), b = mirrored ? l.pixel(v[j].x, -v[j].y) : -1;
            if (a >= 0) scratch[size_t(a)].fetch_add(w, std::memory_order_relaxed);
            if (b >= 0) scratch[size_t(b)].fetch_add(w, std::memory_order_relaxed);
        }
    }

    template <bool S> void chain(const Job& t, const Iteration<S>& k, const Lens& l, Random& rng, std::vector<Z>& v, std::vector<Z>& w) {
        const Window& e = t.v;
        const double side = t.o.formula.box();
        auto inside = [&](Z p) { return e.contains(p.x, p.y); };
        auto anywhere = [&](double re, double im, double a) { double x = re + (rng.u() - .5) * a; return Z{x, im + (rng.u() - .5) * a}; };
        auto visits = [&](Z p, int& n, std::vector<Z>& v) {
            int f = 0;
            n = k.walk(p, t.o.minimum, t.o.maximum, v.data());
            for (int j = 0; j < n; j++) f += inside(v[size_t(j)]);
            return f;
        };
        Z p{};
        int n = 0, f = 0;
        for (int q = 0; q < ATTEMPTS && !f; q++)
            f = visits(p = !t.seeds.empty() ? to_z(t.seeds[size_t(rng.u() * double(t.seeds.size()))]) : rng.u() < .5 ? anywhere(0, 0, side) : anywhere(e.re, e.im, e.width), n, v);
        for (int q = -BURN_IN; f && q < t.steps; q++) {
            const double u = rng.u();
            const bool in_window = u >= ANYWHERE_PART && u < ANYWHERE_PART + WINDOW_PART;
            Z r;
            if (u < ANYWHERE_PART) r = anywhere(0, 0, side);
            else if (in_window) r = anywhere(e.re, e.im, e.width);
            else {
                const double d = JUMP * e.width * std::sqrt(-2 * std::log(1 - rng.u())), a = 6.283185307179586 * rng.u();
                r = {p.x + d * std::cos(a), p.y + d * std::sin(a)};
            }
            int m = 0;
            const int g = in_window && !inside(p) ? 0 : visits(r, m, w);
            if (rng.u() * f < g) p = r, f = g, n = m, std::swap(v, w);
            if (q >= 0) deposit(l, v.data(), n, uint32_t(ORBIT_WEIGHT / f + rng.u()), e.mirrored());
        }
    }

    template <bool S> uint64_t run_(Job& t, int half, uint64_t count, double seconds) {
        const size_t n = t.c.pixels();
        if (n > capacity) {
            scratch.reset(new std::atomic<uint32_t>[n]);
            for (size_t i = 0; i < n; i++) scratch[i].store(0, std::memory_order_relaxed);
            capacity = n;
        }
        const Iteration<S> k{t.o.formula};
        const Lens l(t.c);
        const auto deadline = Clock::now() + std::chrono::duration<double>(seconds);
        const uint64_t chains = uint64_t(std::max(1, 2048 / t.steps)), batch = chains * uint64_t(t.steps);
        const uint64_t batches = (count + batch - 1) / batch;
        std::atomic<uint64_t> next{0}, done{0};
        on_threads(threads, [&](int) {
            std::vector<Z> v(size_t(t.o.maximum)), w(size_t(t.o.maximum));
            uint64_t mine = 0, i;
            while ((Clock::now() < deadline || mine == 0) && (i = next.fetch_add(1)) < batches) {
                Random rng{(t.batches + i) * 0xD1342543DE82EF95u + 77};
                for (uint64_t c = 0; c < chains; c++) chain<S>(t, k, l, rng, v, w);
                mine++;
            }
            done += mine;
        });
        auto& s = t.sum[half];
        parallel_chunks(n, 1 << 16, [&](size_t a, size_t b) {
            for (size_t i = a; i < b; i++) s[i] += float(scratch[i].exchange(0, std::memory_order_relaxed));
        });
        t.batches += done;
        return done * batch;
    }

    template <bool S> void visits_(const Orbits& o, const Window& e, const std::vector<Point>& p, std::vector<float>& result) {
        const Iteration<S> k{o.formula};
        std::atomic<size_t> next{0};
        on_threads(threads, [&](int) {
            std::vector<Z> v(size_t(o.maximum));
            for (size_t a; (a = next.fetch_add(4096)) < p.size();)
                for (size_t i = a; i < std::min(p.size(), a + 4096); i++) {
                    int f = 0;
                    for (int j = 0, n = k.walk(to_z(p[i]), o.minimum, o.maximum, v.data()); j < n; j++) f += e.contains(v[size_t(j)].x, v[size_t(j)].y);
                    result[i] = float(f);
                }
        });
    }

public:
    explicit Cpu(int h) : threads(h > 0 ? h : hardware_threads()) {}
    std::string name() const override { return "CPU, " + std::to_string(threads) + (threads == 1 ? " thread" : " threads"); }
    bool is_gpu() const override { return false; }
    void visits(const Orbits& o, const Window& e, const std::vector<Point>& p, std::vector<float>& result) override {
        result.assign(p.size(), 0.f);
        o.formula.is_classic() ? visits_<true>(o, e, p, result) : visits_<false>(o, e, p, result);
    }
    int open(const Orbits& o, const Canvas& c, const Window& v, int steps, const std::vector<Point>& seeds) override {
        Job t{o, c, v, steps, seeds, {}, 0};
        for (auto& s : t.sum) s.assign(c.pixels(), 0.f);
        jobs.emplace(++last_id, std::move(t));
        return last_id;
    }
    uint64_t run(int id, int half, uint64_t count, double seconds) override {
        Job& t = jobs.at(id);
        return t.o.formula.is_classic() ? run_<true>(t, half, count, seconds) : run_<false>(t, half, count, seconds);
    }
    void read(int id, int half, std::vector<float>& result) override { result = jobs.at(id).sum[half]; }
    void close(int id) override { jobs.erase(id); }
};
}  // namespace

std::unique_ptr<Tracer> cpu_tracer(int threads) { return std::make_unique<Cpu>(threads); }

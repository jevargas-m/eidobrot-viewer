// Orbits on the GPU, with OpenGL 4.3 compute shaders: written for NVIDIA, AMD and Intel with nothing to install but the driver.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <map>

#include "tracer.hpp"

#if defined(_WIN32) && !defined(_WIN64)
#define GLCALL __stdcall
#else
#define GLCALL
#endif

namespace {
using Clock = std::chrono::steady_clock;
double since(Clock::time_point t) { return std::chrono::duration<double>(Clock::now() - t).count(); }

using Enum = unsigned;
using Uint = unsigned;
enum : Enum {
    SSBO = 0x90D2, COMPUTE = 0x91B9, COMPILED = 0x8B81, LINKED = 0x8B82, DYNAMIC = 0x88E8, R32UI = 0x8236, RED_INTEGER = 0x8D94, UNSIGNED_INT = 0x1405,
    SSBO_BARRIER = 0x2000, READ_BARRIER = 0x200, MAJOR_VERSION = 0x821B, MINOR_VERSION = 0x821C, VENDOR = 0x1F00, RENDERER = 0x1F01, SSBO_MAX = 0x90DE
};

#define FUNCTIONS(X) \
    X(const unsigned char*, GetString, (Enum)) X(void, GetIntegerv, (Enum, int*)) X(Enum, GetError, ()) X(void, Finish, ()) \
    X(Uint, CreateShader, (Enum)) X(void, ShaderSource, (Uint, int, const char* const*, const int*)) X(void, CompileShader, (Uint)) \
    X(void, GetShaderiv, (Uint, Enum, int*)) X(void, GetShaderInfoLog, (Uint, int, int*, char*)) X(void, DeleteShader, (Uint)) \
    X(Uint, CreateProgram, ()) X(void, AttachShader, (Uint, Uint)) X(void, LinkProgram, (Uint)) X(void, GetProgramiv, (Uint, Enum, int*)) \
    X(void, GetProgramInfoLog, (Uint, int, int*, char*)) X(void, UseProgram, (Uint)) X(void, DeleteProgram, (Uint)) \
    X(int, GetUniformLocation, (Uint, const char*)) X(void, Uniform1ui, (int, Uint)) X(void, Uniform1i, (int, int)) X(void, Uniform4f, (int, float, float, float, float)) \
    X(void, GenBuffers, (int, Uint*)) X(void, DeleteBuffers, (int, const Uint*)) X(void, BindBuffer, (Enum, Uint)) X(void, BindBufferBase, (Enum, Uint, Uint)) \
    X(void, BufferData, (Enum, ptrdiff_t, const void*, Enum)) X(void, GetBufferSubData, (Enum, ptrdiff_t, ptrdiff_t, void*)) \
    X(void, ClearBufferData, (Enum, Enum, Enum, Enum, const void*)) X(void, DispatchCompute, (Uint, Uint, Uint)) X(void, MemoryBarrier, (Uint))

struct GL {
#define X(R, N, A) R(GLCALL* N) A = nullptr;
    FUNCTIONS(X)
#undef X
};

const char* HEADER = R"(
layout(local_size_x = 64) in;
uniform vec4 lens;                 // re, im, cosine and sine of the rotation times the scale
uniform vec4 box;                  // width and height in pixels, side of the square points are taken from, julia
uniform vec4 extra;                 // c, 1 - julia, mirrored
uniform vec4 window;               // re, im, width
uniform uint minimum, maximum, seed;

uvec3 rng;                         // pcg3d: three numbers per call
vec3 draw() {
    rng = rng * 1664525u + 1013904223u;
    rng.x += rng.y * rng.z; rng.y += rng.z * rng.x; rng.z += rng.x * rng.y;
    rng ^= rng >> 16u;
    rng.x += rng.y * rng.z; rng.y += rng.z * rng.x; rng.z += rng.x * rng.y;
    return vec3(rng >> 8u) * (1.0 / 16777216.0);
}
int pixel(vec2 z) {                 // the imaginary axis across, the real one down
    vec2 d = z - lens.xy;
    vec2 p = vec2(d.y * lens.z + d.x * lens.w, d.x * lens.z - d.y * lens.w) + box.xy * 0.5;
    return (all(greaterThanEqual(p, vec2(0))) && all(lessThan(p, box.xy))) ? int(p.y) * int(box.x) + int(p.x) : -1;
}
bool inside(vec2 z) { return all(lessThanEqual(abs(z - window.xy), window.zz * 0.5)); }
vec2 constant(vec2 p) { return CLASSIC ? p : p * extra.y + vec2(extra.x, 0); }
vec2 start(vec2 p) { return CLASSIC ? vec2(0) : p * box.w; }
bool never_escapes(vec2 z, vec2 c) {
    if (!CLASSIC) return dot(c, c) <= 0.0625 && dot(z, z) <= 0.25;
    float y2 = c.y * c.y, a = c.x - 0.25, q = a * a + y2;
    return q * (q + a) <= 0.25 * y2 || (c.x + 1.0) * (c.x + 1.0) + y2 <= 0.0625;
}
vec2 iterate(vec2 z, vec2 c) {
    if (CONJUGATE) z.y = -z.y;
    vec2 w = vec2(z.x * z.x - z.y * z.y, 2.0 * z.x * z.y);
    for (int e = 2; e < POWER; e++) w = vec2(w.x * z.x - w.y * z.y, w.y * z.x + w.x * z.y);
    if (ABSOLUTE) w.x = abs(w.x);
    return w + c;
}
)";

// One chain per invocation, like Cpu::chain. Walking an orbit, deciding whether to move to it and drawing it share a single loop, so
// that the invocations of a group do not wait for each other at every orbit.
const char* TRACE = R"(
layout(std430, binding = 0) readonly buffer P { vec2 seeds[]; };
layout(std430, binding = 1) buffer H { uint map[]; };
uniform uint steps, seeded, burn_in, attempts;
uniform vec4 jump;                 // short jump, which part goes anywhere, and up to where those of the window; weight of an orbit
void main() {
    rng = uvec3(gl_GlobalInvocationID.x, seed, 0x9E3779B9u);
    draw();
    vec2 p = vec2(0), r, z, c, g;   // the current orbit, the one being tried, and where it is
    uint f = 0u, orbit_end = 0u, visits = 0u, j = 0u, mark = 16u, weight = 0u, tried = 0u;
    int step_ = -int(burn_in);
    bool draws = false, proposes = true, decides = false;
    while (true) {
        if (proposes) {
            proposes = false;
            visits = 0u;
            vec3 a = draw(), b = draw();
            vec2 anywhere = (b.xy - 0.5) * box.z, nearby = window.xy + (b.xy - 0.5) * window.z;
            if (f == 0u) {
                if (tried++ == attempts) break;
                r = seeded > 0u ? seeds[min(uint(a.x * float(seeded)), seeded - 1u)] : a.x < 0.5 ? anywhere : nearby;
            } else if (a.x < jump.y) r = anywhere;
            else if (a.x < jump.z) r = nearby;
            else r = p + jump.x * sqrt(-2.0 * log(1.0 - b.x)) * vec2(cos(6.2831853 * b.y), sin(6.2831853 * b.y));
            c = constant(r); z = start(r); g = z; j = 0u; mark = 16u;
            decides = never_escapes(z, c) || (f > 0u && a.x >= jump.y && a.x < jump.z && !inside(p));
        }
        if (!decides) {
            z = iterate(z, c);
            if (draws) {
                int q = pixel(z), e = extra.z > 0.0 ? pixel(vec2(z.x, -z.y)) : -1;
                if (q >= 0) atomicAdd(map[q], weight);
                if (e >= 0) atomicAdd(map[e], weight);
                if (++j < orbit_end) continue;
                draws = false;
                proposes = true;
                if (++step_ == int(steps)) break;
                continue;
            }
            if (dot(z, z) > 4.0) { decides = true; if (j < minimum) visits = 0u; }
            else {
                visits += uint(inside(z));
                if (z == g || ++j >= maximum) { decides = true; visits = 0u; }
                else if (j == mark + 1u) { g = z; mark *= 2u; }
            }
            if (!decides) continue;
        }
        decides = false;                                                // the one being tried is over: move to it?
        bool first = f == 0u;
        if (first ? visits > 0u : draw().x * float(f) < float(visits)) { p = r; f = visits; orbit_end = j; }
        if (first) { proposes = true; continue; }
        if (step_ < 0) { step_++; proposes = true; continue; }
        weight = uint(jump.w / float(f) + draw().y);
        if (weight == 0u) { proposes = true; if (++step_ == int(steps)) break; continue; }
        draws = true; j = 0u; c = constant(p); z = start(p);
    }
}
)";

const char* VISITS = R"(
layout(std430, binding = 0) readonly buffer L { vec2 points[]; };
layout(std430, binding = 1) writeonly buffer S { float result[]; };
uniform uint count, first_item;
void main() {
    uint i = gl_GlobalInvocationID.x + first_item;
    if (i >= count) return;
    vec2 p = points[i], c = constant(p), z = start(p), g = z;
    result[i] = 0.0;
    if (never_escapes(z, c)) return;
    uint mark = 16u;
    float f = 0.0;
    for (uint j = 0u; j < maximum; j++) {
        z = iterate(z, c);
        if (dot(z, z) > 4.0) { if (j >= minimum) result[i] = f; return; }
        f += float(inside(z));
        if (z == g) return;
        if (j == mark) { g = z; mark *= 2u; }
    }
}
)";

const char* ADD_UP = R"(#version 430
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer H { uint map[]; };
layout(std430, binding = 1) buffer A { float sum[]; };
uniform uint count, first_item;
void main() {
    uint i = gl_GlobalInvocationID.x + first_item;
    if (i < count) { sum[i] += float(map[i]); map[i] = 0u; }
}
)";

struct Job {
    Orbits o;
    Canvas c;
    Window v;
    int steps = 0;
    Uint seeds = 0, seeded = 0, sum[2] = {};
    Uint seed = 1;
    double groups = 64;                                                // how many per dispatch: adjusted so the screen does not freeze
};

constexpr Uint GROUP = 64, MAX_GROUPS = 65535;
constexpr double DISPATCH_SECONDS = .015;                                         // seconds per dispatch

class OpenGL : public Tracer {
    GL gl;
    std::string card;
    std::map<int, Job> jobs;
    std::map<std::pair<int, int>, std::pair<Uint, Uint>> programs;    // type and power -> trace and count visits
    Uint add_up = 0, scratch = 0;
    size_t capacity = 0, maximum = 0;
    int last_id = 0;

    Uint compile(const std::string& s) {
        Uint h = gl.CreateShader(COMPUTE), p = gl.CreateProgram();
        const char* t = s.c_str();
        int ok = 0;
        char log[2000] = "";
        gl.ShaderSource(h, 1, &t, nullptr);
        gl.CompileShader(h);
        gl.GetShaderiv(h, COMPILED, &ok);
        if (!ok) { gl.GetShaderInfoLog(h, sizeof log, nullptr, log); throw Error(std::string("the GPU rejected the program: ") + log); }
        gl.AttachShader(p, h);
        gl.LinkProgram(p);
        gl.GetProgramiv(p, LINKED, &ok);
        gl.DeleteShader(h);
        if (!ok) { gl.GetProgramInfoLog(p, sizeof log, nullptr, log); throw Error(std::string("the GPU rejected the program: ") + log); }
        return p;
    }
    std::pair<Uint, Uint>& program(const Formula& f) {
        std::pair<int, int> k{f.is_classic() ? -1 : int(f.type), f.power};
        auto it = programs.find(k);
        if (it != programs.end()) return it->second;
        auto flag = [](bool b) { return b ? "true" : "false"; };
        std::string header = std::string("#version 430\n#define CLASSIC ") + flag(f.is_classic()) + "\n#define CONJUGATE " + flag(f.type == Formula::Tricorn) +
                          "\n#define ABSOLUTE " + flag(f.type == Formula::Celtic) + "\n#define POWER " + std::to_string(f.power) + "\n" + HEADER;
        Uint a = compile(header + TRACE), b = compile(header + VISITS);
        return programs[k] = {a, b};
    }
    void set_uint(Uint p, const char* n, Uint v) { gl.Uniform1ui(gl.GetUniformLocation(p, n), v); }
    void set_common(Uint p, const Orbits& o, const Canvas& c, const Window& v) {
        gl.UseProgram(p);
        double k = std::max(c.width, c.height) / 2. / c.half;
        gl.Uniform4f(gl.GetUniformLocation(p, "lens"), float(c.re), float(c.im), float(std::cos(c.rotation) * k), float(std::sin(c.rotation) * k));
        gl.Uniform4f(gl.GetUniformLocation(p, "box"), float(c.width), float(c.height), float(o.formula.box()), float(o.formula.julia));
        gl.Uniform4f(gl.GetUniformLocation(p, "extra"), float(o.formula.c), float(1 - o.formula.julia), v.mirrored() ? 1.f : 0.f, 0);
        gl.Uniform4f(gl.GetUniformLocation(p, "window"), float(v.re), float(v.im), float(v.width), 0);
        set_uint(p, "minimum", Uint(o.minimum));
        set_uint(p, "maximum", Uint(o.maximum));
    }
    Uint allocate(size_t bytes, const void* data) {
        if (bytes > maximum) throw Error("this image does not fit in a single block of GPU memory");
        while (gl.GetError()) {}
        Uint b = 0;
        gl.GenBuffers(1, &b);
        gl.BindBuffer(SSBO, b);
        gl.BufferData(SSBO, ptrdiff_t(bytes), data, DYNAMIC);
        if (gl.GetError()) { gl.DeleteBuffers(1, &b); throw Error("not enough GPU memory for an image of this size"); }
        if (!data) gl.ClearBufferData(SSBO, R32UI, RED_INTEGER, UNSIGNED_INT, nullptr);
        return b;
    }
    void release(Uint& b) { if (b) gl.DeleteBuffers(1, &b); b = 0; }
    // Splits n items into dispatches of up to `limit` groups
    void dispatch_all(Uint p, size_t n, Uint limit) {
        for (size_t a = 0; a < n; a += size_t(limit) * GROUP) {
            set_uint(p, "first_item", Uint(a));
            gl.DispatchCompute(Uint(std::min<size_t>(limit, (n - a + GROUP - 1) / GROUP)), 1, 1);
            gl.Finish();
        }
        gl.MemoryBarrier(SSBO_BARRIER | READ_BARRIER);
    }

public:
    OpenGL(GLLoader load, bool emulated) {
#define X(R, N, A) \
    gl.N = reinterpret_cast<R(GLCALL*) A>(load("gl" #N)); \
    if (!gl.N) throw Error("this GPU does not offer OpenGL 4.3 (missing gl" #N ")");
        FUNCTIONS(X)
#undef X
        int mj = 0, mi = 0, limit = 0;
        gl.GetIntegerv(MAJOR_VERSION, &mj);
        gl.GetIntegerv(MINOR_VERSION, &mi);
        if (auto t = gl.GetString(RENDERER)) card = reinterpret_cast<const char*>(t);
        if (mj * 10 + mi < 43) throw Error(card + " only reaches OpenGL " + std::to_string(mj) + "." + std::to_string(mi) + ", and 4.3 is needed");
        for (const char* s : {"llvmpipe", "softpipe", "SwiftShader", "Basic Render", "GDI Generic"})
            if (!emulated && card.find(s) != std::string::npos) throw Error("the system emulates one on the CPU (" + card + ")");
        gl.GetIntegerv(SSBO_MAX, &limit);
        maximum = limit > 0 ? size_t(limit) : size_t(1) << 31;
        add_up = compile(ADD_UP);
        program(Formula{});
    }
    ~OpenGL() override {
        while (!jobs.empty()) close(jobs.begin()->first);
        release(scratch);
        for (auto& p : programs) gl.DeleteProgram(p.second.first), gl.DeleteProgram(p.second.second);
        gl.DeleteProgram(add_up);
    }
    std::string name() const override { return card; }
    bool is_gpu() const override { return true; }

    void visits(const Orbits& o, const Window& v, const std::vector<Point>& points, std::vector<float>& result) override {
        result.assign(points.size(), 0.f);
        if (points.empty()) return;
        Uint p = program(o.formula).second;
        Uint input = allocate(points.size() * sizeof(Point), points.data()), output = allocate(points.size() * 4, nullptr);
        set_common(p, o, {0, 0, 1, 0, 1, 1}, v);
        set_uint(p, "count", Uint(points.size()));
        gl.BindBufferBase(SSBO, 0, input);
        gl.BindBufferBase(SSBO, 1, output);
        dispatch_all(p, points.size(), o.maximum > 500 ? 1024 : 8192);
        gl.BindBuffer(SSBO, output);
        gl.GetBufferSubData(SSBO, 0, ptrdiff_t(result.size() * 4), result.data());
        release(input), release(output);
    }
    int open(const Orbits& o, const Canvas& c, const Window& v, int steps, const std::vector<Point>& seeds) override {
        Job t;
        t.o = o, t.c = c, t.v = v, t.steps = steps, t.seeded = Uint(seeds.size());
        const size_t b = c.pixels() * 4;
        const Point none;
        try {
            if (c.pixels() > capacity) { release(scratch); capacity = 0; scratch = allocate(b, nullptr); capacity = c.pixels(); }
            t.seeds = seeds.empty() ? allocate(sizeof none, &none) : allocate(seeds.size() * sizeof(Point), seeds.data());
            for (auto& s : t.sum) s = allocate(b, nullptr);
        } catch (...) { release(t.seeds); for (auto& s : t.sum) release(s); throw; }
        jobs[++last_id] = t;
        return last_id;
    }
    uint64_t run(int id, int half, uint64_t count, double seconds) override {
        Job& t = jobs.at(id);
        const Uint p = program(t.o.formula).first, per_group = GROUP * Uint(t.steps);
        set_common(p, t.o, t.c, t.v);
        set_uint(p, "steps", Uint(t.steps));
        set_uint(p, "seeded", t.seeded);
        set_uint(p, "burn_in", BURN_IN);
        set_uint(p, "attempts", ATTEMPTS);
        gl.Uniform4f(gl.GetUniformLocation(p, "jump"), float(JUMP * t.v.width), float(ANYWHERE_PART), float(ANYWHERE_PART + WINDOW_PART), float(ORBIT_WEIGHT));
        gl.BindBufferBase(SSBO, 0, t.seeds);
        gl.BindBufferBase(SSBO, 1, scratch);
        const int location = gl.GetUniformLocation(p, "seed");
        uint64_t done = 0;
        const auto t0 = Clock::now();
        do {
            Uint g = Uint(std::clamp(std::min(t.groups, std::ceil(double(count - done) / per_group)), 1., double(MAX_GROUPS)));
            gl.Uniform1ui(location, t.seed++);
            const auto t1 = Clock::now();
            gl.DispatchCompute(g, 1, 1);
            gl.MemoryBarrier(SSBO_BARRIER);
            gl.Finish();
            done += uint64_t(g) * per_group;
            if (g >= Uint(t.groups)) t.groups = std::clamp(t.groups * std::clamp(DISPATCH_SECONDS / std::max(1e-5, since(t1)), .25, 2.), 1., double(MAX_GROUPS));
        } while (done < count && since(t0) < seconds);
        gl.UseProgram(add_up);
        set_uint(add_up, "count", Uint(t.c.pixels()));
        gl.BindBufferBase(SSBO, 0, scratch);
        gl.BindBufferBase(SSBO, 1, t.sum[half]);
        dispatch_all(add_up, t.c.pixels(), MAX_GROUPS);
        gl.UseProgram(0);
        return done;
    }
    void read(int id, int half, std::vector<float>& result) override {
        Job& t = jobs.at(id);
        result.resize(t.c.pixels());
        gl.BindBuffer(SSBO, t.sum[half]);
        gl.GetBufferSubData(SSBO, 0, ptrdiff_t(result.size() * 4), result.data());
    }
    void close(int id) override {
        auto it = jobs.find(id);
        if (it == jobs.end()) return;
        release(it->second.seeds);
        for (auto& s : it->second.sum) release(s);
        jobs.erase(it);
    }
};
}  // namespace

std::unique_ptr<Tracer> opengl_tracer(GLLoader load, bool emulated) { return std::make_unique<OpenGL>(load, emulated); }

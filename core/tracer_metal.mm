// Orbits on the GPU of a Mac, with Metal compute. The same chains as tracer_opengl.cpp: what is drawn must not change, only who draws it.
#define Point MacTypesPoint                                           // the system headers have their own Point
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#undef Point

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <map>

#include "tracer.hpp"

namespace {
using Clock = std::chrono::steady_clock;
double since(Clock::time_point t) { return std::chrono::duration<double>(Clock::now() - t).count(); }

struct Params {                                                       // same layout as in the shader
    float lens[4], box[4], extra[4], window[4], jump[4];
    uint32_t minimum, maximum, seed, steps, seeded, burn_in, attempts, count;
};

const char* SHADER = R"(
#include <metal_stdlib>
using namespace metal;
struct Params {
    float4 lens;                   // re, im, cosine and sine of the rotation times the scale
    float4 box;                    // width and height in pixels, side of the square points are taken from, julia
    float4 extra;                  // c, 1 - julia, mirrored
    float4 window;                 // re, im, width
    float4 jump;                   // short jump, which part goes anywhere, and up to where those of the window; weight of an orbit
    uint minimum, maximum, seed, steps, seeded, burn_in, attempts, count;
};
static float3 draw(thread uint3& r) {  // pcg3d: three numbers per call
    r = r * 1664525u + 1013904223u;
    r.x += r.y * r.z; r.y += r.z * r.x; r.z += r.x * r.y;
    r ^= r >> 16u;
    r.x += r.y * r.z; r.y += r.z * r.x; r.z += r.x * r.y;
    return float3(r >> 8u) * (1.0f / 16777216.0f);
}
static int pixel(float2 z, constant Params& u) {   // the imaginary axis across, the real one down
    float2 d = z - u.lens.xy;
    float2 p = float2(d.y * u.lens.z + d.x * u.lens.w, d.x * u.lens.z - d.y * u.lens.w) + u.box.xy * 0.5f;
    return (all(p >= 0.0f) && all(p < u.box.xy)) ? int(p.y) * int(u.box.x) + int(p.x) : -1;
}
static bool inside(float2 z, constant Params& u) { return all(abs(z - u.window.xy) <= u.window.zz * 0.5f); }
static float2 constant_of(float2 p, constant Params& u) { return CLASSIC ? p : p * u.extra.y + float2(u.extra.x, 0); }
static float2 start_of(float2 p, constant Params& u) { return CLASSIC ? float2(0) : p * u.box.w; }
static bool never_escapes(float2 z, float2 c) {
    if (!CLASSIC) return dot(c, c) <= 0.0625f && dot(z, z) <= 0.25f;
    float y2 = c.y * c.y, a = c.x - 0.25f, q = a * a + y2;
    return q * (q + a) <= 0.25f * y2 || (c.x + 1.0f) * (c.x + 1.0f) + y2 <= 0.0625f;
}
static float2 iterate(float2 z, float2 c) {
    if (CONJUGATE) z.y = -z.y;
    float2 w = float2(z.x * z.x - z.y * z.y, 2.0f * z.x * z.y);
    for (int e = 2; e < POWER; e++) w = float2(w.x * z.x - w.y * z.y, w.y * z.x + w.x * z.y);
    if (ABSOLUTE) w.x = abs(w.x);
    return w + c;
}

kernel void trace(device const float2* seeds [[buffer(0)]], device atomic_uint* map [[buffer(1)]], constant Params& u [[buffer(2)]],
                  uint id [[thread_position_in_grid]]) {
    uint3 rng = uint3(id, u.seed, 0x9E3779B9u);
    draw(rng);
    float2 p = 0, r = 0, z = 0, c = 0, g = 0;   // the current orbit, the one being tried, and where it is
    uint f = 0, orbit_end = 0, visits = 0, j = 0, mark = 16, weight = 0, tried = 0;
    int step_ = -int(u.burn_in);
    bool draws = false, proposes = true, decides = false;
    while (true) {
        if (proposes) {
            proposes = false;
            visits = 0;
            float3 a = draw(rng), b = draw(rng);
            float2 anywhere = (b.xy - 0.5f) * u.box.z, nearby = u.window.xy + (b.xy - 0.5f) * u.window.z;
            if (f == 0) {
                if (tried++ == u.attempts) break;
                r = u.seeded > 0 ? seeds[min(uint(a.x * float(u.seeded)), u.seeded - 1)] : a.x < 0.5f ? anywhere : nearby;
            } else if (a.x < u.jump.y) r = anywhere;
            else if (a.x < u.jump.z) r = nearby;
            else r = p + u.jump.x * sqrt(-2.0f * log(1.0f - b.x)) * float2(cos(6.2831853f * b.y), sin(6.2831853f * b.y));
            c = constant_of(r, u); z = start_of(r, u); g = z; j = 0; mark = 16;
            decides = never_escapes(z, c) || (f > 0 && a.x >= u.jump.y && a.x < u.jump.z && !inside(p, u));
        }
        if (!decides) {
            z = iterate(z, c);
            if (draws) {
                int q = pixel(z, u), e = u.extra.z > 0.0f ? pixel(float2(z.x, -z.y), u) : -1;
                if (q >= 0) atomic_fetch_add_explicit(&map[q], weight, memory_order_relaxed);
                if (e >= 0) atomic_fetch_add_explicit(&map[e], weight, memory_order_relaxed);
                if (++j < orbit_end) continue;
                draws = false;
                proposes = true;
                if (++step_ == int(u.steps)) break;
                continue;
            }
            if (dot(z, z) > 4.0f) { decides = true; if (j < u.minimum) visits = 0; }
            else {
                visits += uint(inside(z, u));
                if (all(z == g) || ++j >= u.maximum) { decides = true; visits = 0; }
                else if (j == mark + 1) { g = z; mark *= 2; }
            }
            if (!decides) continue;
        }
        decides = false;                                                // the one being tried is over: move to it?
        bool first = f == 0;
        if (first ? visits > 0 : draw(rng).x * float(f) < float(visits)) { p = r; f = visits; orbit_end = j; }
        if (first) { proposes = true; continue; }
        if (step_ < 0) { step_++; proposes = true; continue; }
        weight = uint(u.jump.w / float(f) + draw(rng).y);
        if (weight == 0) { proposes = true; if (++step_ == int(u.steps)) break; continue; }
        draws = true; j = 0; c = constant_of(p, u); z = start_of(p, u);
    }
}

kernel void count_visits(device const float2* points [[buffer(0)]], device float* result [[buffer(1)]], constant Params& u [[buffer(2)]],
                         uint i [[thread_position_in_grid]]) {
    float2 p = points[i], c = constant_of(p, u), z = start_of(p, u), g = z;
    result[i] = 0;
    if (never_escapes(z, c)) return;
    uint mark = 16;
    float f = 0;
    for (uint j = 0; j < u.maximum; j++) {
        z = iterate(z, c);
        if (dot(z, z) > 4.0f) { if (j >= u.minimum) result[i] = f; return; }
        f += float(inside(z, u));
        if (all(z == g)) return;
        if (j == mark) { g = z; mark *= 2; }
    }
}

kernel void add_up(device uint* map [[buffer(0)]], device float* sum [[buffer(1)]], uint i [[thread_position_in_grid]]) {
    sum[i] += float(map[i]);
    map[i] = 0;
}
)";

using Buffer = id<MTLBuffer>;
using Pipeline = id<MTLComputePipelineState>;

struct Job {
    Orbits o;
    Canvas c;
    Window v;
    int steps = 0;
    uint32_t seeded = 0, seed = 1;
    Buffer seeds = nil, sum[2] = {nil, nil};
    double groups = 64;                                                // how many per dispatch: adjusted so the screen does not freeze
};
struct Program { Pipeline trace = nil, visits = nil, add_up = nil; };

constexpr uint32_t GROUP = 64, MAX_GROUPS = 65535;
constexpr double DISPATCH_SECONDS = .03;

class Metal : public Tracer {
    id<MTLDevice> device;
    id<MTLCommandQueue> queue;
    std::map<int, Job> jobs;
    std::map<std::pair<int, int>, Program> programs;
    Buffer scratch = nil;
    size_t capacity = 0;
    int last_id = 0;

    Program& program(const Formula& f) {
        const std::pair<int, int> k{f.is_classic() ? -1 : int(f.type), f.power};
        auto it = programs.find(k);
        if (it != programs.end()) return it->second;
        auto flag = [](bool b) { return b ? "true" : "false"; };
        const std::string s = std::string("#define CLASSIC ") + flag(f.is_classic()) + "\n#define CONJUGATE " + flag(f.type == Formula::Tricorn) +
                              "\n#define ABSOLUTE " + flag(f.type == Formula::Celtic) + "\n#define POWER " + std::to_string(f.power) + "\n" + SHADER;
        NSError* e = nil;
        id<MTLLibrary> l = [device newLibraryWithSource:@(s.c_str()) options:nil error:&e];
        auto fail = [&] { return Error(std::string("the GPU rejected the program: ") + (e ? e.localizedDescription.UTF8String : "no details")); };
        if (!l) throw fail();
        auto make = [&](NSString* n) {
            Pipeline p = [device newComputePipelineStateWithFunction:[l newFunctionWithName:n] error:&e];
            if (!p) throw fail();
            return p;
        };
        Program p;
        p.trace = make(@"trace"), p.visits = make(@"count_visits"), p.add_up = make(@"add_up");
        return programs[k] = p;
    }
    Params params(const Orbits& o, const Canvas& c, const Window& v) const {
        Params u{};
        const double k = std::max(c.width, c.height) / 2. / c.half;
        const float lens[4] = {float(c.re), float(c.im), float(std::cos(c.rotation) * k), float(std::sin(c.rotation) * k)};
        const float box[4] = {float(c.width), float(c.height), float(o.formula.box()), float(o.formula.julia)};
        const float extra[4] = {float(o.formula.c), float(1 - o.formula.julia), v.mirrored() ? 1.f : 0.f, 0};
        const float window[4] = {float(v.re), float(v.im), float(v.width), 0};
        const float jump[4] = {float(JUMP * v.width), float(ANYWHERE_PART), float(ANYWHERE_PART + WINDOW_PART), float(ORBIT_WEIGHT)};
        std::memcpy(u.lens, lens, 16), std::memcpy(u.box, box, 16), std::memcpy(u.extra, extra, 16), std::memcpy(u.window, window, 16), std::memcpy(u.jump, jump, 16);
        u.minimum = uint32_t(o.minimum), u.maximum = uint32_t(o.maximum);
        u.burn_in = BURN_IN, u.attempts = ATTEMPTS;
        return u;
    }
    Buffer allocate(size_t bytes, const void* data) {
        Buffer b = bytes <= device.maxBufferLength ? [device newBufferWithLength:bytes options:MTLResourceStorageModeShared] : nil;
        if (!b) throw Error("not enough GPU memory for an image of this size");
        if (data) std::memcpy(b.contents, data, bytes);
        else std::memset(b.contents, 0, bytes);
        return b;
    }
    void dispatch(Pipeline p, Buffer a, Buffer b, const Params* u, size_t threads) {
        id<MTLCommandBuffer> c = [queue commandBuffer];
        id<MTLComputeCommandEncoder> e = [c computeCommandEncoder];
        [e setComputePipelineState:p];
        [e setBuffer:a offset:0 atIndex:0];
        [e setBuffer:b offset:0 atIndex:1];
        if (u) [e setBytes:u length:sizeof *u atIndex:2];
        [e dispatchThreads:MTLSizeMake(threads, 1, 1) threadsPerThreadgroup:MTLSizeMake(GROUP, 1, 1)];
        [e endEncoding];
        [c commit];
        [c waitUntilCompleted];
        if (c.status == MTLCommandBufferStatusError) throw Error(std::string("the GPU stopped: ") + c.error.localizedDescription.UTF8String);
    }

public:
    Metal() : device(MTLCreateSystemDefaultDevice()) {
        if (!device) throw Error("this computer does not offer Metal");
        queue = [device newCommandQueue];
        program(Formula{});
    }
    std::string name() const override { return std::string(device.name.UTF8String) + ", Metal"; }
    bool is_gpu() const override { return true; }

    void visits(const Orbits& o, const Window& v, const std::vector<Point>& points, std::vector<float>& result) override {
        @autoreleasepool {
            result.assign(points.size(), 0.f);
            if (points.empty()) return;
            Buffer in = allocate(points.size() * sizeof(Point), points.data()), out = allocate(points.size() * 4, nullptr);
            const Params u = params(o, {0, 0, 1, 0, 1, 1}, v);
            dispatch(program(o.formula).visits, in, out, &u, points.size());
            std::memcpy(result.data(), out.contents, points.size() * 4);
        }
    }
    int open(const Orbits& o, const Canvas& c, const Window& v, int steps, const std::vector<Point>& seeds) override {
        @autoreleasepool {
            Job t;
            t.o = o, t.c = c, t.v = v, t.steps = steps, t.seeded = uint32_t(seeds.size());
            const Point none;
            if (c.pixels() > capacity) { scratch = nil; capacity = 0; scratch = allocate(c.pixels() * 4, nullptr); capacity = c.pixels(); }
            t.seeds = seeds.empty() ? allocate(sizeof none, &none) : allocate(seeds.size() * sizeof(Point), seeds.data());
            for (auto& s : t.sum) s = allocate(c.pixels() * 4, nullptr);
            jobs[++last_id] = t;
            return last_id;
        }
    }
    uint64_t run(int id, int half, uint64_t count, double seconds) override {
        @autoreleasepool {
            Job& t = jobs.at(id);
            const Program& p = program(t.o.formula);
            const uint64_t per_group = GROUP * uint64_t(t.steps);
            Params u = params(t.o, t.c, t.v);
            u.steps = uint32_t(t.steps), u.seeded = t.seeded;
            uint64_t done = 0;
            const auto t0 = Clock::now();
            do {
                @autoreleasepool {
                    const uint32_t g = uint32_t(std::clamp(std::min(t.groups, std::ceil(double(count - done) / double(per_group))), 1., double(MAX_GROUPS)));
                    u.seed = t.seed++;
                    const auto t1 = Clock::now();
                    dispatch(p.trace, t.seeds, scratch, &u, size_t(g) * GROUP);
                    done += g * per_group;
                    if (g >= uint32_t(t.groups)) t.groups = std::clamp(t.groups * std::clamp(DISPATCH_SECONDS / std::max(1e-5, since(t1)), .25, 2.), 1., double(MAX_GROUPS));
                }
            } while (done < count && since(t0) < seconds);
            dispatch(p.add_up, scratch, t.sum[half], nullptr, t.c.pixels());
            return done;
        }
    }
    void read(int id, int half, std::vector<float>& result) override {
        Job& t = jobs.at(id);
        result.resize(t.c.pixels());
        std::memcpy(result.data(), t.sum[half].contents, result.size() * 4);
    }
    void close(int id) override { jobs.erase(id); }
};
}  // namespace

std::unique_ptr<Tracer> metal_tracer() { return std::make_unique<Metal>(); }

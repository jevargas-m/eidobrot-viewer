// Core tests: no window, no GPU and nothing to download. The argument is spec/test-vectors.json.
#include <cmath>
#include <complex>
#include <functional>
#include <iostream>

#include "drawing.hpp"
#include "examples.hpp"

static int failed = 0, passed = 0;
static void check(bool ok, const std::string& q) { ok ? passed++ : failed++; if (!ok) std::cout << "FAILED: " << q << "\n"; }
static std::string hex(const std::string& s) { std::string o; for (unsigned char c : s) o += "0123456789abcdef"[c >> 4], o += "0123456789abcdef"[c & 15]; return o; }
static bool rejects(const std::function<void()>& f) { try { f(); } catch (const Error&) { return true; } return false; }
static Json with(Json r, const std::string& k, Json v) {
    for (auto& p : r.object) if (p.first == k) { p.second = v; return r; }
    return r.put(k, v);
}
static double mean(const Picture& im) { double s = 0; for (unsigned char c : im.rgb) s += c; return s / double(im.rgb.size()); }

int main(int n, char** v) {
    // sha256, with the example from the standard
    check(sha256("abc").substr(0, 4) == "\xba\x78\x16\xbf", "sha256 of abc");

    // The codes: the same ones the format gives
    if (n > 1) {
        const Json j = Json::read(read_file(v[1]));
        for (auto& c : j.find("recipes")->list) {
            const std::string code = c.find("code")->text;
            for (const char* k : {"recipe", "internal"}) {             // the two spellings give the same code
                const Recipe r = Recipe::from_json(*c.find(k));
                check(r.canonical() == c.find("canonical")->text, std::string(k) + ": canonical form of " + code + ", got " + r.canonical());
                check(hex(sha256(r.canonical())) == c.find("sha256")->text, std::string(k) + ": sha256 of " + code);
                check(r.code() == code, std::string(k) + ": code " + code + ", got " + r.code());
                check(Recipe::from_text(r.to_json().write(1)).code() == code, "write and read " + code);
            }
        }
        auto parse = [](const std::string& t) {
            const Json m = Json::make_object().put("formula", t);
            return Recipe::from_json(with(*Recipe::from_text(EXAMPLE_CLASSIC).to_json().find("recipe"), "model", m));
        };
        const Json& l = *j.find("formulas");
        for (auto& c : l.find("valid")->list) {
            const std::string t = c.find("text")->text, normal = c.find("normal")->text;
            if (!c.find("drawn")->boolean) {                           // well written but not drawn: the message names it in its normal form
                std::string reason;
                try { parse(t); } catch (const Error& e) { reason = e.what(); }
                check(reason.find("cannot draw " + normal) != std::string::npos, "formula that is not drawn: " + t);
            } else check(!rejects([&] { parse(t); }) && parse(t).to_json().find("recipe")->find("model")->find("formula")->text == normal, "formula " + t);
        }
        for (auto& c : l.find("invalid")->list) check(rejects([&] { parse(c.text); }), "badly written formula: " + c.text);
    }

    // What is not understood inside a recipe makes it invalid; outside, it is ignored
    const Recipe base = Recipe::from_text(EXAMPLE_CLASSIC);
    const Json card = base.to_json();
    const Json& inside = *card.find("recipe");
    check(Recipe::from_json(inside).code() == base.code(), "bare recipe");
    check(!rejects([&] { Recipe::from_json(with(card, "unknown", 1)); }), "unknown field outside the recipe");
    check(rejects([&] { Recipe::from_json(with(inside, "unknown", 1)); }), "unknown field inside the recipe");
    check(rejects([&] { Recipe::from_json(with(inside, "mix", Json::make_object())); }), "mix");
    check(rejects([&] { Recipe::from_json(with(inside, "vista", *inside.find("view"))); }), "a field under both of its names");
    check(rejects([&] { Recipe::from_json(with(inside, "model", "flame")); }), "another model");
    check(rejects([&] { Recipe::from_json(with(card, "format", "fractal-recipe/3")); }), "newer version");
    check(card.find("format")->text == "fractal-recipe/2" && !rejects([&] { Recipe::from_json(with(card, "format", "fractal-recipe/1")); }), "writes version 2 and reads version 1");
    check(rejects([&] { Recipe::from_json(with(card, "format", "receta-fractal/2")); }), "the internal spelling only has version 1");
    std::string long_name;
    for (int i = 0; i < 200; i++) long_name += "ñ";
    const Recipe signed_recipe = Recipe::from_json(Recipe::from_json(with(card, "metadata", Json::make_object().put("name", long_name).put("author", "Ana"))).to_json());
    check(signed_recipe.name == long_name && signed_recipe.author == "Ana" && signed_recipe.code() == base.code(), "name and author travel and do not change the code");
    check(rejects([&] { Recipe::from_json(with(card, "metadata", Json::make_object().put("author", long_name + "n"))); }) && rejects([&] { Recipe::from_json(with(card, "metadata", Json::make_object().put("name", ""))); }) && rejects([&] { Recipe::from_json(with(card, "metadata", Json::make_object().put("name", 3))); }), "name and author: texts of 1 to 200 letters");
    check(Recipe::from_json(with(with(inside, "notes", Json::make_object().put("nombre", "old")), "format", "fractal-recipe/1")).name == "old", "the older place for the name, in the notes");
    const Json& meta = *card.find("metadata");
    check(card.object.size() == 3 && meta.find("code")->text == base.code() && meta.find("name")->text == base.name, "only format, metadata and recipe at the top");
    check(Recipe::from_json(with(card, "metadata", Json::make_object())).code() == base.code(), "everything in `metadata` is optional");
    check(!rejects([&] { Recipe::from_json(with(card, "metadata", with(meta, "unknown", 1))); }), "a custom field in `metadata`");
    check(rejects([&] { Recipe::from_json(with(card, "code", base.code())); }) && rejects([&] { Recipe::from_json(with(card, "codigo", base.code())); }), "the same field inside and outside `metadata`");
    check(rejects([&] { Recipe::from_json(with(card, "metadata", 3)); }) && rejects([&] { Recipe::from_json(with(card, "metadata", with(meta, "format", "fractal-recipe/2"))); })
             && rejects([&] { Recipe::from_json(with(card, "metadata", with(meta, "recipe", inside))); }), "what `metadata` cannot hold");
    check(rejects([&] { Recipe::from_json(with(card, "metadata", with(meta, "code", "eb-0000000000"))); }), "wrong code, in `metadata`");
    Json flat_file = Json::make_object().put("format", "fractal-recipe/2").put("name", "Ana").put("code", base.code()).put("recipe", inside);
    check(Recipe::from_json(flat_file).name == "Ana" && Recipe::from_json(flat_file).code() == base.code(), "the same fields, outside `metadata`");
    check(rejects([&] { Recipe::from_json(with(flat_file, "code", "eb-0000000000")); }), "wrong code");
    auto model = [&](const char* name, const char* f) { return with(inside, "model", Json::make_object().put("name", name).put("formula", f)); };
    const Json old_spelling = with(with(inside, "model", "buddhabrot"), "formula", Json::make_object().put("type", "tricorn"));   // the spelling of the first days
    Json without_render = old_spelling;
    for (size_t i = 0; i < without_render.object.size(); i++) if (without_render.object[i].first == "render") without_render.object.erase(without_render.object.begin() + long(i));
    check(Recipe::from_json(without_render).code() == Recipe::from_json(model("tricorn", "conj(z^2)+c")).code(), "old and new spelling, one code");
    check(rejects([&] { Recipe::from_json(old_spelling); }), "`model` as text together with `render`");
    check(rejects([&] { Recipe::from_json(with(inside, "formula", Json::make_object().put("type", "tricorn"))); }), "the formula twice");
    const Json buddhabrot = Json::make_object().put("name", "buddhabrot");
    check(inside.find("render")->find("name")->text == "buddhabrot" && Recipe::from_json(with(inside, "render", "buddhabrot")).code() == base.code(), "`render` as an object or a word");
    for (const Json& x : {Json("lyapunov"), Json(3), Json::make_object(), Json::make_object().put("name", "lyapunov"), Json(buddhabrot).put("unknown", 1)})
        check(rejects([&] { Recipe::from_json(with(inside, "render", x)); }), "another render: " + x.write());
    check(inside.find("sampling")->text == "metropolis" && Recipe::from_json(with(inside, "sampling", Json::make_object().put("name", "metropolis"))).code() == base.code(), "`sampling` as an object or a word");
    const Json narrow = with(inside, "view", Json::from_list({-1, 0, .5}));
    const Json exact_recipe = with(narrow, "sampling", Json::make_object().put("name", "exact"));
    check(Recipe::from_json(exact_recipe).exact && Recipe::from_json(exact_recipe).code() == Recipe::from_json(with(narrow, "sampling", "exact")).code() && Recipe::from_json(exact_recipe).code() != Recipe::from_json(narrow).code(), "exact sampling");
    check(Recipe::from_json(exact_recipe).to_json().find("recipe")->find("sampling")->text == "exact", "writes exact sampling");
    for (const Json& x : {Json("random"), Json(3), Json::make_object(), Json::make_object().put("name", "random"), Json::make_object().put("name", "exact").put("unknown", 1)})
        check(rejects([&] { Recipe::from_json(with(narrow, "sampling", x)); }), "another sampling: " + x.write());
    check(rejects([&] { Recipe::from_json(model("tricorn", "z^2 + c")); }), "a name that belongs to another formula");
    check(!rejects([&] { Recipe::from_json(model("my favorite", "z^2 + c")); }), "a free name");
    check(rejects([&] { Recipe::from_json(model("burning_ship", "abs(z)^2 + c")); }), "formula that is not drawn");
    for (const char* s : {"", "{", "[1,]", "{\"a\":1,\"a\":2}", "{\"a\":1} x", "{\"view\":[1,2]}", "3", "\"\\u12\"", "1e999"})
        check(rejects([&] { Recipe::from_text(s); }), std::string("broken text: ") + s);

    // Zoom: the point under the cursor does not move
    Recipe z = base;
    z.frame = {.1, -.2, .7, .5}, z.aspect = 1.6;
    const auto before = z.plane(.3, .8);
    z.zoom_at(3, .3, .8);
    const auto later = z.plane(.3, .8), f = z.fraction(before[0], before[1]);
    check(std::hypot(before[0] - later[0], before[1] - later[1]) < 1e-12 && std::abs(f[0] - .3) + std::abs(f[1] - .8) < 1e-9, "zoom keeps its point still");
    check(std::abs(z.frame[2] - .7 - std::log2(3)) < 1e-12, "zoom goes as close as asked");
    Recipe m = base;                                                   // look right and down: what was at (0.6, 0.7) moves to the center
    m.frame = {.1, -.2, .7, .5}, m.aspect = 1.6;
    const auto expected = m.plane(.6, .7);
    m.look(.1, .2);
    check(std::hypot(m.plane(.5, .5)[0] - expected[0], m.plane(.5, .5)[1] - expected[1]) < 1e-12, "panning the frame");
    z.zoom_at(1e9, .5, .5);
    check(z.half() > 4e-4, "zoom has a limit");

    for (double p : {.2, .6216667, 1., 1.6, 5.}) {                      // 24 megapixels at any aspect
        Recipe q = base;
        q.aspect = p;
        const auto [w, h] = q.dimensions(q.side_for(MAX_MEGAPIXELS));
        check(std::abs(w * double(h) / 24e6 - 1) < .001 && std::max(w, h) <= MAX_SIDE, "24 megapixels at aspect " + std::to_string(p));
    }

    // A small drawing with each sampling, and its PNG there and back
    auto t = cpu_tracer();
    Drawing d(*t);
    for (bool narrow : {false, true}) {
        Recipe r = base;
        if (narrow) r.zoom_at(16, .5, .3);                              // this close, sampling becomes exact
        d.set(r, 96, 10);
        while (d.advance(1)) {}
        const Picture im = d.painting().paint();
        check(im.width == 96 && im.height == 96 && im.rgb.size() == 96 * 96 * 3, "picture dimensions");
        double difference = 0;                                                // without zooming, it is its own mirror image
        for (size_t y = 0; y < 96; y++) for (size_t x = 0; x < 48; x++) difference += std::abs(int(im.rgb[(y * 96 + x) * 3]) - int(im.rgb[(y * 96 + 95 - x) * 3]));
        check(mean(im) > 8 && mean(im) < 200, "the picture is neither empty nor burnt out: " + std::to_string(mean(im)));
        check(difference / (96 * 48) < 3, "it is its own mirror image: " + std::to_string(difference / (96 * 48)));
        save_png("test.png", im, &r);
        check(std::abs(png_size(96, 96) - double(read_file("test.png").size())) < 1000, "the announced PNG size: " + std::to_string(read_file("test.png").size()));
        Recipe same = Recipe::open("test.png");
        check(same.code() == r.code(), "the recipe travels inside the PNG");
    }
    {                                                                  // a close framing: drawn exact, it is a crop of the whole photo
        Recipe close = base;
        close.zoom_at(3, .5, .5);
        auto draw = [&](const Recipe& r, int side, Method m) { d.set(r, side, 40, m); while (d.advance(1)) {} return d.painting().paint(); };
        const Picture whole = draw(base, 192, Method::Exact), exact = draw(close, 64, Method::Exact), fast = draw(close, 64, Method::Fast);
        auto away = [&](const Picture& im) {
            double s = 0;
            for (size_t y = 0; y < 64; y++) for (size_t x = 0; x < 64; x++) s += std::abs(int(im.rgb[(y * 64 + x) * 3]) - int(whole.rgb[((y + 64) * 192 + x + 64) * 3]));
            return s / (64 * 64);
        };
        const double e = away(exact), a = away(fast);
        check(e < .6 * a, "up close, the exact drawing is a crop of the whole photo: " + std::to_string(e) + ", and on the fast track " + std::to_string(a));
    }
    {                                                                  // very close, where few orbits cross: the same figure and exposure as from afar, or none
        Recipe afar = base;                                            // the one of examples/virgen.json, with one layer
        afar.view = {-1.55, 0, 1.2}, afar.aspect = .621667, afar.frame = {-.024295, -.255481, .935745, .030862};
        afar.layers = {{7, 12, .719, .948, .853, {1, 1, 1}}}, afar.background = {0, 0, 0};
        afar.look(.036, 0), afar.zoom_at(16, .5, .5);
        Recipe close = afar, closest = afar;
        close.zoom_at(4, .5, .5), closest.zoom_at(1e9, .5, .5);
        auto draw = [&](const Recipe& r, int side, int quality, Method m) { d.set(r, side, quality, m); while (d.advance(1)) {} return d.painting(); };
        Painting a = draw(afar, 256, 200, Method::Exact), b = draw(close, 64, 200, Method::Exact);
        check(a.doubt.empty() && b.doubt.empty(), "a close framing with enough orbits is painted");
        const Picture whole = a.paint(), part = b.paint();
        const int x0 = (whole.width - part.width) / 2, y0 = (whole.height - part.height) / 2;
        double s[5] = {};
        for (int y = 0; y < part.height; y++)
            for (int x = 0; x < part.width; x++) {
                const double u = part.rgb[size_t(y * part.width + x) * 3], v = whole.rgb[size_t((y + y0) * whole.width + x + x0) * 3];
                s[0] += u, s[1] += v, s[2] += u * u, s[3] += v * v, s[4] += u * v;
            }
        const double n = part.width * part.height, like = (s[4] - s[0] * s[1] / n) / std::sqrt((s[2] - s[0] * s[0] / n) * (s[3] - s[1] * s[1] / n));
        check(like > .8, "very close, the same figure as from afar: " + std::to_string(like));
        check(std::abs(s[0] / s[1] - 1) < .2, "and the same exposure: " + std::to_string(s[0] / s[1]));
        check(!draw(close, 64, 20, Method::Recipe).doubt.empty(), "grain is not passed off as a figure");
        d.set(closest, 64, 20, Method::Exact);
        while (d.advance(1)) {}
        check(d.ready() && !d.painting().doubt.empty(), "without enough orbits it says so");
        check(draw(base, 64, 20, Method::Recipe).doubt.empty(), "and the whole view raises no doubt");
    }
    {                                                                  // flat regions: what the orbit does, against what is known exactly
        check(fate_of(2, -2.1, 0, 50, 3).escape == 0 && fate_of(2, .5, 0, 50, 0).escape == 4, "the step at which an orbit escapes");
        for (const auto& [re, im] : {std::pair{.1, .2}, {-.5, .1}, {.24, .01}, {-.74, .005}}) {
            const std::complex<double> c(re, im);
            const Fate f = fate_of(2, re, im, 50, 3);                   // cycles of 1 and 2 have a formula
            check(f.period == 1 && std::abs(f.multiplier - std::abs(1. - std::sqrt(1. - 4. * c))) < 1e-9, "multiplier of a cycle of 1");
        }
        for (double re : {-1., -.9, -1.2, -.76}) check(fate_of(2, re, .01, 50, 3).period == 2 && std::abs(fate_of(2, re, .01, 50, 3).multiplier - 4 * std::hypot(re + 1, .01)) < 1e-9, "multiplier of a cycle of 2");
        check(fate_of(2, -.1226, .7449, 50, 3).period == 3 && fate_of(2, -.1226, .7449, 50, 2).period == 0, "a cycle of 3, and not looking for it");
        check(fate_of(3, .1, .1, 50, 2).period == 1 && fate_of(2, .3, .6, 50, 3).period == 0, "z^3, and a point without a short cycle");

        const Json r = Json::read(R"({"view": [-0.5, 0, 3.3], "frame": [0, 0, 0, 0], "background": [0, 0, 1], "render": {"name": "orbit-regions", "regions": [
            {"survives": 1, "color": [0, 1, 0]}, {"period": 1, "multiplier": 1, "color": [1, 0, 0]}, {"period": 1, "multiplier": 0.5, "color": [1, 1, 1]}]}})");
        const Recipe flat = Recipe::from_json(r);
        check(Recipe::from_json(flat.to_json()).code() == flat.code() && flat.to_json().find("recipe")->find("layers") == nullptr, "regions, written and read");
        Recipe turned = flat;
        std::swap(turned.regions[1], turned.regions[2]);
        check(turned.code() != flat.code(), "the order of the regions changes the code");
        d.set(flat, 99, 9);
        while (d.advance(1)) {}
        const Picture im = d.painting().paint();
        auto at = [&](double re, double i) { const auto p = flat.fraction(re, i); const size_t k = (size_t(p[1] * 99) * 99 + size_t(p[0] * 99)) * 3; return im.rgb[k] << 16 | im.rgb[k + 1] << 8 | im.rgb[k + 2]; };
        check(at(-2.1, 0) == 0x0000ff && at(-1, 0) == 0x00ff00 && at(-.6, 0) == 0xff0000 && at(0, 0) == 0xffffff, "each region with its exact color");
        {                                                              // without its background: what no region covers is clear, and the rest keeps its color
            Recipe cut = flat;
            cut.regions.erase(cut.regions.begin());
            d.set(cut, 99, 16);
            while (d.advance(1)) {}
            const Picture whole = d.painting().paint(), clear = d.painting().paint(true);
            bool same = true, solid = true;
            size_t none = 0, all = 0, edge = 0;
            for (size_t i = 0; i < 99 * 99; i++) {
                const int a = clear.alpha[i];
                a == 0 ? none++ : a == 255 ? all++ : edge++;
                for (size_t c = 0; c < 3; c++) same &= std::abs((clear.rgb[i * 3 + c] * a + (c == 2 ? 255 : 0) * (255 - a)) / 255. - whole.rgb[i * 3 + c]) < 1.5;
                if (a) solid &= clear.rgb[i * 3] >= 254;                 // red or white, with no blue rim
            }
            check(whole.alpha.empty() && none > 1000 && all > 500 && edge > 20, "a transparent background, with soft edges");
            check(same && solid, "put back on its background, it is the same picture, and its edges carry no background color");
            save_png("clear.png", clear, &cut);
            check(Recipe::open("clear.png").code() == cut.code() && std::abs(png_size(99, 99, true) - double(read_file("clear.png").size())) < 1200, "the transparent PNG, its size and its recipe");
            d.set(base, 64, 1);
            check(rejects([&] { d.painting().paint(true); }), "a buddhabrot has no background to take out");
        }
        const Json& render = *r.find("render");
        auto one = [&](const char* g) { return with(r, "render", with(render, "regions", Json::read(std::string("[") + g + "]"))); };
        check(!rejects([&] { Recipe::from_json(one(R"({"survives": 2, "color": [0, 0, 0]})")); }), "a single region");
        for (const char* g : {"", "3", R"({"color": [0, 0, 0]})", R"({"survives": 2})", R"({"survives": 0, "color": [0, 0, 0]})", R"({"survives": 2.5, "color": [0, 0, 0]})", R"({"survives": 2, "color": [0, 0, 2]})",
                              R"({"period": 2, "color": [0, 0, 0]})", R"({"period": 13, "multiplier": 1, "color": [0, 0, 0]})", R"({"period": 2, "multiplier": 0, "color": [0, 0, 0]})", R"({"period": 2, "multiplier": 1, "survives": 2, "color": [0, 0, 0]})"})
            check(rejects([&] { Recipe::from_json(one(g)); }), std::string("a region that is not valid: ") + g);
        check(rejects([&] { Recipe::from_json(with(r, "sampling", "metropolis")); }) && rejects([&] { Recipe::from_json(with(r, "layers", *inside.find("layers"))); }), "regions with sampling or layers");
        check(rejects([&] { Recipe::from_json(with(r, "render", "orbit-regions")); }) && rejects([&] { Recipe::from_json(with(r, "model", Json::make_object().put("formula", "conj(z)^2 + c"))); })
                 && rejects([&] { Recipe::from_json(with(r, "model", Json::make_object().put("formula", "z^2 + c").put("julia", .5))); }), "regions that are not defined");
    }
    Recipe empty = base;                                               // with julia 1 and c = 0, nothing lasts between 1000 and 2000 steps
    empty.formula.julia = 1;
    empty.layers.resize(1);
    empty.layers[0].minimum = 1000, empty.layers[0].maximum = 2000;
    d.set(empty, 64, 5);
    while (d.advance(1)) {}
    check(mean(d.painting().paint()) < 12, "a layer without orbits stays empty");

#ifdef VIEWER_METAL
    // The GPU must count the visits of each orbit as the CPU does. The two round differently, so a few points on an edge may not match
    std::unique_ptr<Tracer> gpu;
    try { gpu = metal_tracer(); } catch (const std::exception& e) { std::cout << "Metal not tested: " << e.what() << "\n"; }
    if (gpu) {
        std::vector<Formula> formulas(6);
        formulas[1].type = Formula::Tricorn, formulas[2].type = Formula::Celtic, formulas[3].type = formulas[4].type = Formula::Multibrot;
        formulas[3].power = 3, formulas[4].power = 8, formulas[5].julia = .4, formulas[5].c = -.3;
        std::vector<Point> points;
        for (int y = 0; y < 200; y++) for (int x = 0; x < 200; x++) points.push_back({float(x) * .02f - 1.993f, float(y) * .02f - 1.987f});
        for (auto& f : formulas) {
            std::vector<float> a, b;
            const Orbits o{f, 3, 60};
            const Window w{-.4, .1, 1.7};
            t->visits(o, w, points, a), gpu->visits(o, w, points, b);
            size_t same = 0, some = 0;
            for (size_t i = 0; i < points.size(); i++) same += a[i] == b[i], some += a[i] > 0;
            check(some > 500 && double(same) > .99 * double(points.size()), std::string("Metal counts visits like the CPU: ") + f.name() + ", " + std::to_string(same) + " of " + std::to_string(points.size()));
        }
        Drawing g(*gpu);                                               // and paint the same picture
        std::vector<Picture> pictures;
        for (Drawing* x : {&d, &g}) {
            x->set(base, 96, 200);
            while (x->advance(1)) {}
            pictures.push_back(x->painting().paint());
        }
        double difference = 0;
        for (size_t i = 0; i < pictures[0].rgb.size(); i++) difference += std::abs(int(pictures[0].rgb[i]) - int(pictures[1].rgb[i]));
        check(difference / double(pictures[0].rgb.size()) < 2, "Metal paints like the CPU: mean difference " + std::to_string(difference / double(pictures[0].rgb.size())));
    }
#endif

    std::cout << passed << " passed, " << failed << " failed\n";
    return failed ? 1 : 0;
}

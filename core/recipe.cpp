#include "recipe.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace {
constexpr double NEAREST = 5e-4, FARTHEST = 3;                              // limits of half(): any closer and the GPU's single-precision floats run out

void require(bool ok, const std::string& reason) { if (!ok) throw Error(reason); }
std::string english(const std::string& field);                          // the field's name in the shared spelling, for messages

double number(const Json* j, const std::string& q, double lo, double hi) {
    require(j && j->type == Json::Number && j->number >= lo && j->number <= hi, q);
    return j->number;
}

template <size_t N> std::array<double, N> list(const Json* j, const std::string& field) {
    require(j && j->type == Json::List && j->list.size() == N, "`" + english(field) + "` must have " + std::to_string(N) + " numbers");
    std::array<double, N> o;
    for (size_t i = 0; i < N; i++) o[i] = number(&j->list[i], "`" + english(field) + "` must hold numbers", -1e6, 1e6);
    return o;
}

// Rule 3 of the format: inside the recipe, anything not understood makes it invalid
void only(const Json& j, std::initializer_list<const char*> fields, const std::string& where) {
    for (auto& p : j.object)
        require(std::any_of(fields.begin(), fields.end(), [&](const char* c) { return p.first == c; }),
              where + ": this viewer does not know `" + english(p.first) + "`, so it could not draw it right");
}

const char* const REGIONS = "orbit-regions";

// `render` and `sampling` can be {"name": "..."} or just the word
const Json* word(const Json* j, const std::string& where) {
    if (!j || j->type != Json::Object) return j;
    only(*j, {"nombre"}, where);
    require(j->find("nombre"), where + ": `name` is missing");
    return j->find("nombre");
}

double round6(double v) { return std::nearbyint(v * 1e6) / 1e6; }

Formula formula_from(const Json* j) {
    Formula f;
    if (!j) return f;
    require(j->type == Json::Object, "`formula` must be an object with `type`");
    const Json* t = j->find("tipo");
    require(t && t->type == Json::Text, "`formula`: `type` is missing");
    if (t->text == "mandelbrot") f.type = Formula::Mandelbrot;
    else if (t->text == "tricorn") f.type = Formula::Tricorn;
    else if (t->text == "celta") f.type = Formula::Celtic;
    else if (t->text == "multibrot") f.type = Formula::Multibrot;
    else throw Error("this viewer cannot draw the formula `" + t->text + "`");
    if (f.type == Formula::Multibrot) {
        only(*j, {"tipo", "potencia", "julia", "c"}, "`formula`");
        double p = j->find("potencia") ? number(j->find("potencia"), "`power` goes from 2 to 8", 2, 8) : 2;
        require(p == std::floor(p), "this viewer only draws whole powers");
        f.power = int(p);
        if (f.power == 2) f.type = Formula::Mandelbrot;
    } else only(*j, {"tipo", "julia", "c"}, "`formula`");
    if (j->find("julia")) f.julia = round6(number(j->find("julia"), "`julia` goes from 0 to 1", 0, 1));
    if (j->find("c")) f.c = round6(number(j->find("c"), "`c` is a real number from -2 to 2", -2, 2));
    if (f.julia == 0) f.c = 0;                                         // with julia 0 it does not change the image
    return f;
}

// The format has two spellings and one code: the internal one, in Spanish, and the shared one, in English with everything in view
// (SPECIFICATION.md, section 6). On reading, everything becomes internal, because the code is computed from those names.
using Names = std::vector<std::pair<const char*, const char*>>;      // shared, internal
const Names CARD{{"format", "formato"}, {"code", "codigo"}, {"name", "nombre"}, {"author", "autor"}, {"recipe", "receta"}, {"size", "tamano"}, {"volume", "volumen"}, {"provenance", "procedencia"}, {"made_with", "hecho_con"}, {"notes", "notas"}};
const Names RECIPE{{"model", "modelo"}, {"render", "pintado"}, {"sampling", "muestreo"}, {"view", "vista"}, {"aspect", "proporcion"}, {"frame", "encuadre"}, {"layers", "capas"}, {"background", "fondo"}, {"mix", "mezcla"}, {"finish", "acabado"}};
const Names LAYER{{"iterations", "rango"}, {"black", "negro"}, {"span", "amplitud"}};
const Names FORMULA{{"type", "tipo"}, {"power", "potencia"}};
const Names MODEL{{"name", "nombre"}};
const Names VALUES{{"fractal-recipe/1", "receta-fractal/1"}, {"fractal-recipe/2", "receta-fractal/1"}, {"celtic", "celta"}, {"burning_ship", "nave"}, {"exact", "exacto"}};

std::string english(const std::string& field) {
    for (auto* t : {&RECIPE, &LAYER, &FORMULA, &CARD, &MODEL}) for (auto& n : *t) if (field == n.second) return n.first;
    return field;
}

void to_internal(Json& j, std::initializer_list<const Names*> tables) {
    for (auto& p : j.object)
        for (auto* t : tables) for (auto& n : *t) if (p.first == n.first) p.first = n.second;
    for (size_t a = 0; a < j.object.size(); a++)
        for (size_t b = 0; b < a; b++) require(j.object[a].first != j.object[b].first, "`" + english(j.object[a].first) + "` appears twice");
}

void value_to_internal(Json& j) {
    for (auto& n : VALUES) if (j.type == Json::Text && j.text == n.first) j.text = n.second;
}

void recipe_to_internal(Json& r) {
    to_internal(r, {&CARD, &RECIPE});
    for (auto& p : r.object) {
        value_to_internal(p.second);
        if (p.first == "capas") for (auto& c : p.second.list) to_internal(c, {&LAYER});
        if (p.first == "modelo" || p.first == "pintado" || p.first == "muestreo") to_internal(p.second, {&MODEL});
        if (p.first == "muestreo") for (auto& q : p.second.object) value_to_internal(q.second);
        if (p.first == "formula") { to_internal(p.second, {&FORMULA}); for (auto& q : p.second.object) value_to_internal(q.second); }
    }
}

const char* formula_type(const Formula& f) {
    static const char* n[] = {"mandelbrot", "tricorn", "celta", "multibrot"};
    return n[f.type];
}

// The shared recipe's model carries one step of the iteration written in a closed language: conj(z)^2 + c. It is read here without
// executing anything, and becomes the internal `formula`. One `^` or one function at a time, from the outside in, until only z is left.
const char* const REGISTERED[] = {"mandelbrot", "tricorn", "celta", "multibrot", "nave"};

struct Written { std::string before; int n = 1; std::string after; };  // function on z, power, function on the result

std::string text_of(const Written& e) {
    const std::string x = (e.before.empty() ? "z" : e.before + "(z)") + "^" + std::to_string(e.n);
    return (e.after.empty() ? x : e.after + "(" + x + ")") + " + c";
}

Written parse_formula(const std::string& original) {
    const std::string d = "the formula `" + original.substr(0, 80) + "` ";
    require(original.size() <= 80, d + "is too long");
    std::string x;
    for (char ch : original) if (!std::strchr(" \t\r\n\f\v", ch)) x += ch;
    require(x.size() > 2 && x.compare(x.size() - 2, 2, "+c") == 0, d + "must end in + c");
    x.resize(x.size() - 2);
    std::vector<std::string> steps;                                    // each entry is a function or, if it starts with a digit, a power
    while (x != "z") {
        const size_t digits = x.find_last_not_of("0123456789");
        if (digits != std::string::npos && digits > 0 && digits + 1 < x.size() && x[digits] == '^') {
            require(x.size() - digits <= 2, d + "has a power outside 2 to 8");
            steps.push_back(x.substr(digits + 1));
            x.resize(digits);
            continue;
        }
        const size_t a = x.find('(');
        const std::string f = x.substr(0, a);
        require(a != std::string::npos && x.back() == ')' && (f == "conj" || f == "abs" || f == "absre" || f == "absim"),
              d + "is not in the language: only z, c, ^ with a whole number from 2 to 8, conj, abs, absre and absim");
        steps.push_back(f);
        x = x.substr(a + 1, x.size() - a - 2);
    }
    std::reverse(steps.begin(), steps.end());
    auto power = [](const std::string& p) { return std::isdigit((unsigned char)p[0]) != 0; };
    const auto i = std::find_if(steps.begin(), steps.end(), power), j = std::find_if_not(i, steps.end(), power);
    std::vector<std::string> before(steps.begin(), i), after(j, steps.end());
    Written e;
    for (auto k = i; k != j; k++) e.n = std::min(99, e.n * std::stoi(*k));
    if (before.empty() && !after.empty() && after[0] == "conj") before.push_back("conj"), after.erase(after.begin());   // conj(z^n) is conj(z)^n
    require(i != j && before.size() <= 1 && after.size() <= 1 && (after.empty() || (after[0] != "conj" && !power(after[0]))),
          d + "does not fit this version: one function on z, one power and one function on the result");
    require(e.n >= 2 && e.n <= 8, d + "has a power outside 2 to 8");
    if (!before.empty()) e.before = before[0];
    if (!after.empty()) e.after = after[0];
    return e;
}

Written written(const Formula& f) { return {f.type == Formula::Tricorn ? "conj" : "", f.power, f.type == Formula::Celtic ? "absre" : ""}; }

Json formula_from_model(const Json& m) {
    only(m, {"nombre", "formula", "julia", "c"}, "`model`");
    const Json* t = m.find("formula");
    require(t && t->type == Json::Text, "`model`: `formula` is missing, written like z^2 + c");
    const Written e = parse_formula(t->text);
    std::string type;
    if (e.before.empty() && e.after.empty()) type = e.n == 2 ? "mandelbrot" : "multibrot";
    else if (e.n == 2 && e.before == "conj" && e.after.empty()) type = "tricorn";
    else if (e.n == 2 && e.before.empty() && e.after == "absre") type = "celta";
    else throw Error("this viewer cannot draw " + text_of(e) + " yet");
    if (const Json* n = m.find("nombre")) {                           // the name is for people; if it is a registered one, it must be the right one
        require(n->type == Json::Text && !n->text.empty(), "`model`: `name` must be a short text");
        Json its_own = *n;
        value_to_internal(its_own);
        require(its_own.text == type || std::none_of(std::begin(REGISTERED), std::end(REGISTERED), [&](const char* r) { return its_own.text == r; }),
              "`model`: it is named " + n->text + ", but its formula is " + text_of(e));
    }
    Json f = Json::make_object().put("tipo", type);
    if (type == "multibrot") f.put("potencia", e.n);
    for (const char* k : {"julia", "c"}) if (m.find(k)) f.put(k, *m.find(k));
    return f;
}

long long millionths(double v) { return std::llrint(v * 1e6); }      // ties go to even, as the format requires

std::string text(const std::vector<long long>& v) {
    std::string o = "[";
    for (size_t i = 0; i < v.size(); i++) o += (i ? "," : "") + std::to_string(v[i]);
    return o + "]";
}

uint32_t be32(const std::string& s, size_t i) {
    return uint32_t((unsigned char)s[i]) << 24 | uint32_t((unsigned char)s[i + 1]) << 16 | uint32_t((unsigned char)s[i + 2]) << 8 | (unsigned char)s[i + 3];
}

// The JSON that Eidobrot writes in its PNGs: an uncompressed iTXt chunk named `eidobrot`
std::string from_png(const std::string& s) {
    const std::string key("eidobrot\0", 9);
    for (size_t i = 8; i + 12 <= s.size();) {
        size_t n = be32(s, i);
        if (n > s.size() - i - 12) break;
        if (s.compare(i + 4, 4, "iTXt") == 0 && s.compare(i + 8, std::min<size_t>(9, n), key) == 0 && n > 11) {
            require(s[i + 17] == 0, "the recipe in this PNG is compressed, and this viewer cannot read it");
            size_t a = i + 19, stop = i + 8 + n;                        // two texts follow, language and translated keyword, each ending in a zero
            for (int k = 0; k < 2; k++) {
                a = s.find('\0', a);
                require(a != std::string::npos && a < stop, "the recipe in this PNG is damaged");
                a++;
            }
            return s.substr(a, stop - a);
        }
        i += n + 12;
    }
    throw Error("this PNG has no recipe inside. Chats and social networks usually strip it: use the original file or its JSON");
}
}  // namespace

const char* Formula::name() const {
    static const char* multi[] = {"z³ + c", "z^4 + c", "z^5 + c", "z^6 + c", "z^7 + c", "z^8 + c"};
    switch (type) {
        case Tricorn: return "Tricorn: conj(z)² + c";
        case Celtic: return "Celtic: |Re(z²)| + i·Im(z²) + c";
        case Multibrot: return multi[power - 3];
        default: return "z² + c";
    }
}

double Recipe::half() const { return view[2] / 2 * std::exp2(-frame[2]); }
std::array<double, 2> Recipe::center() const { return {view[0] + frame[1] * view[2] / 2, view[1] + frame[0] * view[2] / 2}; }

int Recipe::side_for(double megapixels) const { return int(std::nearbyint(std::sqrt(megapixels * 1e6 * std::max(aspect, 1 / aspect)))); }

std::array<int, 2> Recipe::dimensions(int side) const {
    if (aspect <= 1) return {std::max(1, int(std::nearbyint(side * aspect))), side};
    return {side, std::max(1, int(std::nearbyint(side / aspect)))};
}

std::array<double, 2> Recipe::plane(double x, double y) const {
    const double w = aspect <= 1 ? aspect : 1, h = aspect <= 1 ? 1 : 1 / aspect, a = frame[3];
    const double gx = (2 * x - 1) * w * half(), gy = (2 * y - 1) * h * half();
    return {center()[0] + gx * std::sin(a) + gy * std::cos(a), center()[1] + gx * std::cos(a) - gy * std::sin(a)};
}

std::array<double, 2> Recipe::fraction(double re, double im) const {
    const double w = aspect <= 1 ? aspect : 1, h = aspect <= 1 ? 1 : 1 / aspect, a = frame[3];
    const double dy = (re - center()[0]) / half(), dx = (im - center()[1]) / half();
    return {((dx * std::cos(a) + dy * std::sin(a)) / w + 1) / 2, ((dy * std::cos(a) - dx * std::sin(a)) / h + 1) / 2};
}

void Recipe::drag(double x, double y) {
    double w = aspect <= 1 ? aspect : 1, h = aspect <= 1 ? 1 : 1 / aspect, s = std::exp2(-frame[2]), a = frame[3];
    double gx = -2 * x * w, gy = -2 * y * h;
    frame[0] += (gx * std::cos(a) - gy * std::sin(a)) * s;
    frame[1] += (gx * std::sin(a) + gy * std::cos(a)) * s;
    for (int i : {0, 1}) frame[i] = std::clamp(frame[i], -8 / view[2], 8 / view[2]);
}

void Recipe::round_frame() { for (double& x : frame) x = std::nearbyint(x * 1e7) / 1e7; }

void Recipe::zoom_at(double factor, double x, double y) {
    factor = std::clamp(factor, half() / FARTHEST, half() / NEAREST);
    drag(.5 - x, .5 - y);                                             // the point goes to the center, zooms, and returns to its place
    frame[2] += std::log2(factor);
    drag(x - .5, y - .5);
}

std::string Recipe::canonical() const {
    std::vector<std::vector<long long>> cs;
    for (auto& c : layers)
        cs.push_back({c.minimum, c.maximum, millionths(c.black), millionths(c.span), millionths(c.gamma),
                      millionths(c.color[0]), millionths(c.color[1]), millionths(c.color[2])});
    std::sort(cs.begin(), cs.end());
    auto m = [](auto& v) { std::vector<long long> o; for (double x : v) o.push_back(millionths(x)); return text(o); };
    std::string o = "[" + m(view) + "," + std::to_string(millionths(aspect)) + "," + m(frame) + ",[";
    for (size_t i = 0; i < cs.size(); i++) o += (i ? "," : "") + text(cs[i]);
    o += "]," + m(background);
    if (exact) o += ",\"exacto\"";
    if (!formula.is_classic() || by_regions()) o += ",{";
    if (!formula.is_classic()) {
        o += "\"formula\":{";
        if (formula.c != 0) o += "\"c\":" + std::to_string(millionths(formula.c)) + ",";
        if (formula.julia != 0) o += "\"julia\":" + std::to_string(millionths(formula.julia)) + ",";
        if (formula.power != 2) o += "\"potencia\":" + std::to_string(millionths(formula.power)) + ",";
        o += std::string("\"tipo\":\"") + formula_type(formula) + "\"}";
        if (!by_regions()) o += "}";
    }
    if (by_regions()) {                                                // its own fields, in alphabetical order; the regions keep theirs, because each covers the earlier ones
        o += std::string(formula.is_classic() ? "" : ",") + "\"render\":{\"name\":\"" + REGIONS + "\",\"regions\":[";
        for (size_t i = 0; i < regions.size(); i++) {
            const Region& g = regions[i];
            o += std::string(i ? "," : "") + "{\"color\":" + m(g.color);
            if (g.period) o += ",\"multiplier\":" + std::to_string(millionths(g.multiplier)) + ",\"period\":" + std::to_string(millionths(g.period)) + "}";
            else o += ",\"survives\":" + std::to_string(millionths(g.survives)) + "}";
        }
        o += "]}}";
    }
    return o + "]";
}

std::string Recipe::code() const {
    std::string h = sha256(canonical());
    uint64_t n = 0;
    for (int i = 0; i < 7; i++) n = n << 8 | (unsigned char)h[size_t(i)];
    n >>= 6;                                                           // the first 50 bits
    std::string o = "eb-";
    for (int s = 45; s >= 0; s -= 5) o += "0123456789abcdefghjkmnpqrstvwxyz"[n >> s & 31];
    return o;
}

Json Recipe::to_json() const {
    auto l = [](auto& v) { return Json::from_list({v.begin(), v.end()}); };
    Json f = Json::make_object(), r = Json::make_object(), cs;
    f.put("name", formula.type == Formula::Celtic ? "celtic" : formula_type(formula)).put("formula", text_of(written(formula)));
    f.put("julia", formula.julia).put("c", formula.c);
    cs.type = Json::List;
    for (auto& c : layers)
        cs.list.push_back(Json::make_object().put("iterations", Json::from_list({double(c.minimum), double(c.maximum)})).put("black", c.black)
                               .put("span", c.span).put("gamma", c.gamma).put("color", l(c.color)));
    Json render = Json::make_object().put("name", by_regions() ? REGIONS : "buddhabrot");
    if (by_regions()) {
        Json gs;
        gs.type = Json::List;
        for (auto& g : regions) {
            Json o = Json::make_object();
            g.period ? o.put("period", g.period).put("multiplier", g.multiplier) : o.put("survives", g.survives);
            gs.list.push_back(o.put("color", l(g.color)));
        }
        render.put("regions", gs);
    }
    r.put("model", f).put("render", render);
    if (!by_regions()) r.put("sampling", exact ? "exact" : "metropolis");
    r.put("view", l(view)).put("aspect", aspect).put("frame", l(frame));
    if (!by_regions()) r.put("layers", cs);
    r.put("background", l(background));
    Json m = Json::make_object();                                        // everything that is not the recipe
    if (!name.empty()) m.put("name", name);
    if (!author.empty()) m.put("author", author);
    m.put("code", code()).put("made_with", "eidobrot-viewer " VIEWER_VERSION);
    return Json::make_object().put("format", "fractal-recipe/2").put("metadata", m).put("recipe", r);
}

Recipe Recipe::from_json(const Json& original) {
    require(original.type == Json::Object, "the recipe must be an object");
    Json j = Json::make_object();
    for (auto& p : original.object) {                                  // what comes in `metadata` means the same as if it were outside
        if (p.first != "metadata" && p.first != "metadatos") { j.object.push_back(p); continue; }
        require(p.second.type == Json::Object, "`metadata` must be an object");
        for (auto& q : p.second.object) {
            for (const char* k : {"format", "formato", "recipe", "receta", "metadata", "metadatos"}) require(q.first != k, "`metadata` cannot hold `" + q.first + "`");
            j.object.push_back(q);
        }
    }
    const bool card = j.find("receta") || j.find("recipe");
    card ? to_internal(j, {&CARD}) : recipe_to_internal(j);
    for (auto& p : j.object) {
        if (p.first == "formato") value_to_internal(p.second);
        if (p.first == "receta") recipe_to_internal(p.second);
    }
    if (const Json* f = j.find("formato")) {
        const std::string pre = "receta-fractal/";
        require(f->type == Json::Text && (f->text.compare(0, pre.size(), pre) == 0 || f->text.compare(0, 15, "fractal-recipe/") == 0), "`format` must be fractal-recipe/2");
        require(f->text == pre + "1", "this recipe uses a newer version of the format (" + f->text + ")");
    }
    require(!j.find("mezcla") || !card, "`mix` goes inside `recipe`");
    const Json* inside = j.find("receta");
    require(!inside || inside->type == Json::Object, "`recipe` must be an object");
    const Json& r = inside ? *inside : j;
    require(!r.find("mezcla"), "this photo is remastered: its channel mix cannot be drawn here yet");
    require(!r.find("acabado"), "this photo was finished in another program, so it cannot be drawn again");
    const Json *model = r.find("modelo"), *render = r.find("pintado");
    if (model && model->type == Json::Text) {                       // the earliest shared JSONs said how it is drawn this way
        require(!render, "`model` is an object with the formula; how it is drawn goes in `render`");
        std::swap(model, render);
    }
    const Json* regions = nullptr;
    if (render && render->type == Json::Object && render->find("nombre") && render->find("nombre")->text == REGIONS) {
        only(*render, {"nombre", "regions"}, "`render`");
        regions = render->find("regions");
        require(regions && regions->type == Json::List && !regions->list.empty() && regions->list.size() <= 24, "`render`: `regions` must have 1 to 24 regions");
        require(!r.find("capas") && !r.find("muestreo"), "`orbit-regions` has neither `layers` nor `sampling`: its colors go in `regions`");
    } else {
        render = word(render, "`render`");
        require(!render || (render->type == Json::Text && render->text == "buddhabrot"), "this viewer can only render as buddhabrot or, with its regions, as orbit-regions");
    }
    require(!model || model->type == Json::Object, "`model` must be an object with `formula`");
    require(!model || !r.find("formula"), "the formula goes in `model` or in `formula`, not in both");
    if (inside) only(r, {"modelo", "pintado", "vista", "proporcion", "encuadre", "capas", "fondo", "muestreo", "formula", "procedencia", "volumen", "tamano", "codigo"}, "recipe");
    else only(r, {"modelo", "pintado", "vista", "proporcion", "encuadre", "capas", "fondo", "muestreo", "formula", "procedencia", "volumen", "tamano", "codigo", "formato", "notas", "hecho_con"}, "recipe");

    Recipe o;
    o.view = list<3>(r.find("vista"), "vista");
    require(o.view[2] >= .01 && o.view[2] <= 6 && std::abs(o.view[0]) <= 3, "`view` is out of range");
    require(o.view[1] == 0, "`view` must be centered on the real axis (im = 0)");
    if (r.find("proporcion")) o.aspect = number(r.find("proporcion"), "`aspect` (width over height) goes from 0.2 to 5", .2, 5);
    o.frame = list<4>(r.find("encuadre"), "encuadre");
    require(o.half() >= NEAREST / 2 && o.half() <= 2 * FARTHEST, "`frame`: too close or too far for this viewer");
    o.background = list<3>(r.find("fondo"), "fondo");
    if (const Json* m = word(r.find("muestreo"), "`sampling`"); m && !(m->type == Json::Text && m->text == "metropolis")) {
        require(m->type == Json::Text && m->text == "exacto" && o.view[2] < 1, "`sampling` can only be metropolis, or exact in views narrower than 1");
        o.exact = true;
    }
    if (regions) for (auto& c : regions->list) {
        require(c.type == Json::Object, "each region must be an object");
        const bool cycle = c.find("period") != nullptr;
        cycle ? only(c, {"period", "multiplier", "color"}, "region with `period`") : only(c, {"survives", "color"}, "region");
        Region g;
        auto whole = [&](const char* k, double lo, double hi) {
            const std::string q = std::string("region: `") + k + "` is a whole number from " + std::to_string(int(lo)) + " to " + std::to_string(int(hi));
            const double x = number(c.find(k), q, lo, hi);
            require(x == std::floor(x), q);
            return int(x);
        };
        if (cycle) {
            g.period = whole("period", 1, 12);
            g.multiplier = round6(number(c.find("multiplier"), "region: `multiplier` goes from 0.001 to 1", .001, 1));
        } else g.survives = whole("survives", 1, 1000);
        g.color = list<3>(c.find("color"), "color");
        for (double x : g.color) require(x >= 0 && x <= 1, "region: `color` goes from 0 to 1, because it covers what is under it");
        o.regions.push_back(g);
    }
    const Json* cs = r.find("capas");
    const std::vector<Json> none;
    require(regions || (cs && cs->type == Json::List && !cs->list.empty() && cs->list.size() <= 24), "`layers` must have 1 to 24 layers");
    for (auto& c : regions ? none : cs->list) {
        require(c.type == Json::Object, "each layer must be an object");
        only(c, {"rango", "color", "negro", "amplitud", "gamma"}, "layer");
        Layer k;
        auto g = list<2>(c.find("rango"), "rango");
        require(g[0] >= 0 && g[1] > g[0] && g[1] <= 20000 && g[0] == std::floor(g[0]) && g[1] == std::floor(g[1]), "`iterations` is two whole numbers, [minimum, maximum], up to 20000");
        k.minimum = int(g[0]), k.maximum = int(g[1]);
        k.black = number(c.find("negro"), "`black` goes from 0 to 1", 0, 1);
        k.span = number(c.find("amplitud"), "`span` goes from 0 to 1", 0, 1);
        k.gamma = number(c.find("gamma"), "`gamma` goes from 0.01 to 20", .01, 20);
        k.color = list<3>(c.find("color"), "color");
        o.layers.push_back(k);
    }
    if (model) { const Json f = formula_from_model(*model); o.formula = formula_from(&f); }
    else o.formula = formula_from(r.find("formula"));
    require(!regions || ((o.formula.type == Formula::Mandelbrot || o.formula.type == Formula::Multibrot) && o.formula.julia == 0),
            "`orbit-regions` is only defined for z^2 + c to z^8 + c, with `julia` at 0");

    for (const Json* x : {static_cast<const Json*>(&j), &r})
        if (const Json* c = x->find("codigo"))
            require(c->type == Json::Text && c->text == o.code(), "`code` does not match the recipe, which is " + o.code() + ": one was changed without the other");
    for (auto [field, a] : {std::pair{"nombre", &o.name}, std::pair{"autor", &o.author}})
        if (const Json* t = j.find(field)) {
            const auto letters = std::count_if(t->text.begin(), t->text.end(), [](char ch) { return (ch & 0xC0) != 0x80; });
            require(t->type == Json::Text && letters >= 1 && letters <= 200, "`" + english(field) + "` must be a text of 1 to 200 letters");
            *a = t->text;
        }
    if (const Json* n = j.find("notas"); n && o.name.empty()) if (const Json* m = n->find("nombre")) if (m->type == Json::Text) o.name = m->text;
    for (const Json* x : {static_cast<const Json*>(&j), &r})
        if (const Json* v = x->find("volumen"))
            if (std::any_of(v->object.begin(), v->object.end(), [](auto& p) { return p.second.number != 0; })) {
                o.notes.push_back("The original photo has volume (shadow, cloud or glow). It is drawn here without it.");
                break;
            }
    return o;
}

std::string read_file(const std::string& path) {
    std::ifstream f(std::filesystem::u8path(path), std::ios::binary);
    require(bool(f), "could not open " + path);
    return {std::istreambuf_iterator<char>(f), {}};
}

void write_file(const std::string& path, const std::string& data) {
    std::ofstream f(std::filesystem::u8path(path), std::ios::binary);
    f << data;
    f.close();
    require(bool(f), "could not write " + path);
}

Recipe Recipe::open(const std::string& path) {
    std::string s = read_file(path);
    return from_text(s.compare(0, 8, "\x89PNG\r\n\x1a\n") == 0 ? from_png(s) : s);
}

std::string sha256(const std::string& s) {
    static const uint32_t K[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    std::string m = s + '\x80';
    while (m.size() % 64 != 56) m += '\0';
    for (int i = 7; i >= 0; i--) m += char(uint64_t(s.size()) * 8 >> (8 * i) & 255);
    auto r = [](uint32_t x, int n) { return x >> n | x << (32 - n); };
    for (size_t b = 0; b < m.size(); b += 64) {
        uint32_t w[64], a[8];
        for (int i = 0; i < 16; i++) w[i] = be32(m, b + size_t(i) * 4);
        for (int i = 16; i < 64; i++) w[i] = w[i - 16] + (r(w[i - 15], 7) ^ r(w[i - 15], 18) ^ w[i - 15] >> 3) + w[i - 7] + (r(w[i - 2], 17) ^ r(w[i - 2], 19) ^ w[i - 2] >> 10);
        std::copy(h, h + 8, a);
        for (int i = 0; i < 64; i++) {
            uint32_t t = a[7] + (r(a[4], 6) ^ r(a[4], 11) ^ r(a[4], 25)) + ((a[4] & a[5]) ^ (~a[4] & a[6])) + K[i] + w[i];
            uint32_t u = (r(a[0], 2) ^ r(a[0], 13) ^ r(a[0], 22)) + ((a[0] & a[1]) ^ (a[0] & a[2]) ^ (a[1] & a[2]));
            for (int k = 7; k > 0; k--) a[k] = a[k - 1];
            a[4] += t, a[0] = t + u;
        }
        for (int i = 0; i < 8; i++) h[i] += a[i];
    }
    std::string o;
    for (uint32_t x : h) for (int i = 24; i >= 0; i -= 8) o += char(x >> i & 255);
    return o;
}

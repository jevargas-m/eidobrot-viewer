// The window: load a recipe, see its settings, draw it and zoom.
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <future>
#include <iostream>
#include <tuple>

#include "logo.hpp"
#include "cli.hpp"

namespace fs = std::filesystem;

namespace {
#if defined(_WIN32) && !defined(_WIN64)
#define GLCALL __stdcall
#else
#define GLCALL
#endif

// An image on the graphics card. Only these OpenGL functions are needed besides what ImGui brings
class Texture {
    using Uint = unsigned;
    void(GLCALL* Gen)(int, Uint*) = nullptr;
    void(GLCALL* Bind)(unsigned, Uint) = nullptr;
    void(GLCALL* Image)(unsigned, int, int, int, int, int, unsigned, unsigned, const void*) = nullptr;
    void(GLCALL* Param)(unsigned, unsigned, int) = nullptr;
    void(GLCALL* Store)(unsigned, int) = nullptr;
    Uint id = 0;

public:
    void set(const Picture& im) {
        if (!id) {
            auto f = [](auto& p, const char* n) { p = reinterpret_cast<std::remove_reference_t<decltype(p)>>(glfwGetProcAddress(n)); };
            f(Gen, "glGenTextures"), f(Bind, "glBindTexture"), f(Image, "glTexImage2D"), f(Param, "glTexParameteri"), f(Store, "glPixelStorei");
            Gen(1, &id);
        }
        Bind(0x0DE1, id);
        Param(0x0DE1, 0x2801, 0x2601), Param(0x0DE1, 0x2800, 0x2601), Param(0x0DE1, 0x2802, 0x812F), Param(0x0DE1, 0x2803, 0x812F);
        Store(0x0CF5, 1);
        Image(0x0DE1, 0, 0x8051, im.width, im.height, 0, 0x1907, 0x1401, im.rgb.data());
        Bind(0x0DE1, 0);
    }
    explicit operator bool() const { return id != 0; }
    ImTextureID imgui_id() const { return ImTextureID(id); }
};

// Paints on another thread: the window never stops
struct Painter {
    std::future<Picture> f;
    Recipe source;                                                         // the recipe of that picture
    int generation = 0;
    bool busy() const { return f.valid(); }
    void start(Painting p, const Recipe& r, int v) {
        source = r, generation = v;
        f = std::async(std::launch::async, [p = std::move(p)]() mutable { return p.paint(); });
    }
    bool ready() const { return f.valid() && f.wait_for(std::chrono::seconds(0)) == std::future_status::ready; }
};

// A length meant for 15-point type, on the current screen: on very dense ones everything grows together
float scaled(float v) { return v * ImGui::GetFontSize() / 15; }

struct App {
    Context& gl;
    Mode mode;
    int threads, quality;
    int method;                                                        // a `Method`
    std::string reason, error, notice;
    std::unique_ptr<Tracer> t;
    std::unique_ptr<Drawing> d;

    Recipe r, original;
    bool loaded = false, pending = false;
    double moved_at = 0, shown = -1;                                     // when it moved; and how far along the last picture was
    int side = 0, generation = 0;                                             // changes with each new drawing, to drop earlier pictures

    Texture texture;
    Recipe in_texture;
    std::string doubt;                                                   // why the current framing is not shown
    bool has_texture = false;
    Painter painter;

    std::unique_ptr<Drawing> photo;                                      // the one being saved, at its own size
    Recipe photo_recipe;
    std::string photo_path;
    std::future<void> saving;
    int photo_side = 2048;
    int megapixels = 4;
    bool custom = false, transparent = false, photo_transparent = false;

    std::unique_ptr<Tracer> second_tracer;                                 // the CPU, to compare it in the test
    std::unique_ptr<Test> test;
    std::vector<Texture> test_textures;
    int test_side = 2048;
    bool with_recipe = true;

    char path[1024] = "";
    std::string file_name = "recipe";
    fs::path folder = fs::current_path();
    std::vector<std::pair<std::string, bool>> files;                // name, is a folder

    App(Context& c, Mode m, int h, int q, Method how) : gl(c), mode(m), threads(h), quality(q), method(int(how)) { engine(); }

    // What can fail on the GPU, such as memory, does not close the program
    template <class F> void guarded(F f) {
        try { f(); } catch (const std::exception& e) { error = e.what(); d.reset(); photo.reset(); test.reset(); pending = false; }
    }

    void engine() {
        d.reset(), photo.reset(), test.reset(), t.reset();
        t = choose_tracer(mode, gl, threads, reason);
        d = std::make_unique<Drawing>(*t);
        changed(0);
    }
    void changed(double delay = .12) { pending = loaded; moved_at = glfwGetTime() + delay; }

    void load(const Recipe& fresh, const std::string& name) {
        r = original = fresh;
        loaded = true, has_texture = false, doubt.clear(), error.clear(), notice.clear();
        file_name = name;
        if (!d) d = std::make_unique<Drawing>(*t);
        changed(0);
    }
    void reframe(const std::vector<Reframe>& steps) { if (loaded) r = reframed(r, steps), changed(0); }      // Reset goes back to the file's own
    void open(const std::string& p) {
        try {
            load(Recipe::open(p), fs::u8path(p).stem().u8string());
            const fs::path c = fs::absolute(fs::u8path(p)).parent_path();
            if (c != folder) folder = c, files.clear();
        } catch (const std::exception& e) { error = e.what(); }
    }
    void list_files() {
        files.clear();
        std::error_code ec;
        for (auto it = fs::directory_iterator(folder, fs::directory_options::skip_permission_denied, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
            const std::string n = it->path().filename().u8string();
            std::error_code e2;
            const bool is_dir = it->is_directory(e2);
            std::string x = it->path().extension().u8string();
            for (char& c : x) c = char(std::tolower((unsigned char)c));
            if (n[0] != '.' && (is_dir || x == ".json" || x == ".png")) files.emplace_back(n, is_dir);
        }
        std::sort(files.begin(), files.end(), [](auto& a, auto& b) { return a.second != b.second ? a.second : a.first < b.first; });
    }

    // ---------------------------------------------------------- work done on each frame
    bool work() {
        bool busy = false;
        if (saving.valid()) {
            busy = true;
            if (saving.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
                guarded([&] { saving.get(); notice = "Photo saved to " + photo_path; });
                saving = {};
            }
        }
        if (painter.ready()) {
            const int source = painter.generation;
            guarded([&] {
                Picture im = painter.f.get();
                if (source == generation && !im.rgb.empty()) texture.set(im), in_texture = painter.source, has_texture = true;
            });
        }
        if (test) {
            guarded([&] {
                if (!test->advance(.03)) return;
                busy = true;
            });
            if (busy) return true;
        }
        if (photo) {
            guarded([&] {
                if (photo->advance(t->is_gpu() ? .025 : .08)) return;
                Painting done = photo->painting();
                if (!done.doubt.empty()) { error = done.doubt + ". No photo was saved"; photo.reset(); return; }
                saving = std::async(std::launch::async, [p = std::move(done), r = photo_recipe, f = photo_path, clear = photo_transparent]() mutable { save_png(f, p.paint(clear), &r); });
                photo.reset();
            });
            return true;
        }
        if (pending && side && glfwGetTime() >= moved_at) {
            pending = false, shown = -1, generation++, doubt.clear();
            guarded([&] { d->set(r, side, quality, Method(method)); });
        }
        if (d && loaded && !pending) {
            guarded([&] {
                busy |= d->advance(t->is_gpu() ? .02 : .06);     // on the CPU it is better to let go less often
                // Each new picture waits until it is worth it: a third more orbits than the last one
                const double p = d->progress();
                if (!painter.busy() && d->has_picture() && shown < 1 && (shown < 0 || p >= 1 || p > shown * 1.33 + .01)) {
                    shown = p;
                    Painting now = d->painting();
                    // A false figure is never shown: while it can still improve, the previous picture stays; at the end, the reason takes its place
                    if (now.doubt.empty()) painter.start(std::move(now), r, generation);
                    else if (d->ready()) doubt = now.doubt, has_texture = false;
                }
            });
        }
        return busy || pending || painter.busy();
    }

    // ---------------------------------------------------------- panel
    void masthead() {
        const float width = std::min(scaled(190), ImGui::GetContentRegionAvail().x);
        const ImVec2 at = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton("logo", ImVec2(width, width * LOGO_HEIGHT / LOGO_WIDTH)))
            if (auto open_url = ImGui::GetPlatformIO().Platform_OpenInShellFn) open_url(ImGui::GetCurrentContext(), WEBSITE);
        if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        draw_logo(ImGui::GetWindowDrawList(), at, width);
        ImGui::TextLinkOpenURL(std::strchr(WEBSITE, '/') + 2, WEBSITE);
        ImGui::Spacing();
    }

    void panel() {
        masthead();
        ImGui::TextWrapped("%s", (t->is_gpu() ? "GPU: " + t->name() : t->name()).c_str());
        if (!t->is_gpu() && !reason.empty()) ImGui::TextDisabled("No GPU (?)"), ImGui::SetItemTooltip("%s", reason.c_str());
        int m = int(mode);
        bool switched = ImGui::RadioButton("Automatic", &m, 0);
        ImGui::SameLine(); switched |= ImGui::RadioButton("GPU", &m, 1);
        ImGui::SameLine(); switched |= ImGui::RadioButton("CPU", &m, 2);
        if (switched) { mode = Mode(m); engine(); }
        if (ImGui::Button("Test this computer")) ImGui::OpenPopup("Test");
        test_window();

        ImGui::SeparatorText("Recipe");
        if (ImGui::Button("Open…")) { list_files(); ImGui::OpenPopup("Open recipe"); }
        ImGui::SameLine();
        if (ImGui::Button("Paste JSON")) {
            const char* s = ImGui::GetClipboardText();
            try { load(Recipe::from_text(s ? s : ""), "recipe"); } catch (const std::exception& e) { error = std::string("The clipboard does not hold a recipe: ") + e.what(); }
        }
        open_window();
        for (auto& e : simple_recipes()) {
            if (&e != &simple_recipes()[0]) ImGui::SameLine();
            if (ImGui::SmallButton(e.name.c_str())) load(e, e.name);
        }
        if (!error.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, .5f, .4f, 1));
            ImGui::TextWrapped("%s", error.c_str());
            ImGui::PopStyleColor();
        }
        if (!notice.empty()) ImGui::TextWrapped("%s", notice.c_str());
        if (!loaded) return;

        ImGui::SeparatorText("Settings");
        const std::string code = r.code();
        if (!original.name.empty()) ImGui::TextWrapped("%s", original.name.c_str());
        if (!original.author.empty()) ImGui::TextDisabled("by %s", original.author.c_str());
        ImGui::TextUnformatted(code.c_str());
        if (code != original.code()) ImGui::SameLine(), ImGui::TextDisabled("from %s", original.code().c_str());
        row("Formula", "%s", r.formula.name());
        if (r.formula.julia != 0) row("Julia", "%.4g, c %.4g", r.formula.julia, r.formula.c);
        if (r.by_regions()) row("Render", "%s", "orbit-regions");
        else row("Sampling", "%s", r.exact ? "exact" : "metropolis");
        row("View", "re %.4f, width %.4f", r.view[0], r.view[2]);
        row("Center", "%.6f, %.6f", r.center()[0], r.center()[1]);
        row("Longest side", "%.6f", 2 * r.half());
        row("Rotation", "%.2f degrees", r.frame[3] * 57.29577951);
        row("Aspect", "%.3f", r.aspect);
        row("Background", "%s", "");
        ImGui::SameLine(0, 0);
        swatch("background", r.background, false);
        if (r.by_regions() && ImGui::BeginTable("regions", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
            for (const char* c : {"Region", "Color"}) ImGui::TableSetupColumn(c);
            ImGui::TableHeadersRow();
            for (size_t i = 0; i < r.regions.size(); i++) {
                auto& g = r.regions[i];
                ImGui::PushID(int(i));
                ImGui::TableNextColumn();
                if (g.period) ImGui::Text("Cycle of %d, below %.3g", g.period, g.multiplier);
                else ImGui::Text("Inside until step %d", g.survives);
                ImGui::TableNextColumn(); swatch("color", g.color, false);
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        if (!r.by_regions() && ImGui::BeginTable("layers", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
            for (const char* c : {"Steps", "Color", "Black", "Span", "Gamma"}) ImGui::TableSetupColumn(c);
            ImGui::TableHeadersRow();
            for (size_t i = 0; i < r.layers.size(); i++) {
                auto& c = r.layers[i];
                ImGui::PushID(int(i));
                ImGui::TableNextColumn(); ImGui::Text("%d-%d", c.minimum, c.maximum);
                ImGui::TableNextColumn(); swatch("color", c.color, true);
                ImGui::TableNextColumn(); ImGui::Text("%.3f", c.black);
                ImGui::TableNextColumn(); ImGui::Text("%.3f", c.span);
                ImGui::TableNextColumn(); ImGui::Text("%.2f", c.gamma);
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        for (auto& a : r.notes) ImGui::TextWrapped("%s", a.c_str());

        ImGui::SeparatorText("Drawing");
        ImGui::SetNextItemWidth(-scaled(90));
        ImGui::SliderInt("Quality", &quality, 5, 200, "%d", ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp);
        if (ImGui::IsItemDeactivatedAfterEdit()) changed();
        ImGui::SetItemTooltip("Orbits per pixel. More: less grain, and it takes longer");
        ImGui::BeginDisabled(r.exact || r.by_regions());
        ImGui::SetNextItemWidth(-scaled(90));
        if (ImGui::Combo("Method", &method, "As the recipe says\0Exact\0Fast track\0")) changed(0);
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("How orbits are chosen. The fast track can change the figure in close framings");
        if (ImGui::Button("Zoom in")) zoom(2, .5, .5);
        ImGui::SameLine(); if (ImGui::Button("Zoom out")) zoom(.5, .5, .5);
        ImGui::SameLine(); if (ImGui::Button("Reset")) r = original, changed(0);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Pan");
        ImGui::PushItemFlag(ImGuiItemFlags_ButtonRepeat, true);
        for (auto& [q, x, y] : {std::tuple{"Left", -1, 0}, {"Right", 1, 0}, {"Up", 0, -1}, {"Down", 0, 1}}) {
            ImGui::SameLine();
            if (ImGui::Button(q)) nudge(x, y);
            ImGui::SetItemTooltip("Or the arrow keys. With Shift, in small steps");
        }
        ImGui::PopItemFlag();
        if (ImGui::Button("Save recipe")) {
            try { const std::string p = free_name(folder, file_name + "-" + code, ".json"); write_file(p, to_save().to_json().write(2) + "\n"); notice = "Recipe saved to " + p; error.clear(); }
            catch (const std::exception& e) { error = e.what(); }
        }
        ImGui::SeparatorText("Photo");
        ImGui::BeginDisabled(photo || saving.valid());
        pick_photo_size();
        if (r.by_regions()) {
            ImGui::Checkbox("Transparent background", &transparent);
            ImGui::SetItemTooltip("Saves the photo without its background. The window still shows it");
        }
        if (ImGui::Button("Save photo")) {
            guarded([&] {
                photo_recipe = to_save();
                photo_transparent = transparent && r.by_regions();
                photo_path = free_name(folder, file_name + "-" + code + "-" + std::to_string(photo_side), ".png");
                photo = std::make_unique<Drawing>(*t);
                photo->set(photo_recipe, photo_side, quality, Method(method));
                notice.clear(), error.clear();
            });
        }
        ImGui::EndDisabled();
        if (photo) { ImGui::ProgressBar(float(photo->progress())); if (ImGui::SmallButton("Cancel")) photo.reset(); }
        else if (saving.valid()) ImGui::TextUnformatted("Removing grain and saving...");
    }

    Recipe to_save() const {                                      // with the decimals it is written with: the code is that of what ends up in the file
        Recipe s = r;
        s.round_frame();
        return s;
    }
    template <class... A> static void row(const char* q, const char* f, A... a) {
        ImGui::TextDisabled("%s", q);
        ImGui::SameLine(scaled(110));
        ImGui::Text(f, a...);
    }
    // A subtracting color is shown by its absolute value, with a minus sign
    static void swatch(const char* id, const std::array<double, 3>& c, bool sign) {
        const bool subtracts = c[0] + c[1] + c[2] < 0;
        const double brightest = std::max({1., std::abs(c[0]), std::abs(c[1]), std::abs(c[2])});      // over 1, the hue is kept
        const ImVec4 v(float(std::abs(c[0]) / brightest), float(std::abs(c[1]) / brightest), float(std::abs(c[2]) / brightest), 1);
        const float h = ImGui::GetTextLineHeight();
        ImGui::ColorButton(id, v, ImGuiColorEditFlags_NoTooltip, ImVec2(h * 1.4f, h));
        ImGui::SetItemTooltip("%s%.3f  %.3f  %.3f", sign && subtracts ? "Subtracts: " : "", c[0], c[1], c[2]);
        if (sign && subtracts) ImGui::SameLine(0, scaled(3)), ImGui::TextUnformatted("-");
    }
    // Ready-made sizes or a custom one, with what each would give
    void pick_photo_size() {
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::BeginCombo("##size", custom ? "Custom" : (std::to_string(megapixels) + (megapixels == 1 ? " megapixel" : " megapixels")).c_str(), ImGuiComboFlags_HeightLargest)) {
            for (int m : {1, 2, 4, 6, 8, 12, 16, MAX_MEGAPIXELS}) {
                const auto [w, h] = r.dimensions(r.side_for(m));
                char q[80];
                std::snprintf(q, sizeof q, "%d MP: %d x %d px, %.0f MB", m, w, h, png_size(w, h, transparent && r.by_regions()) / 1e6);
                if (ImGui::Selectable(q, !custom && m == megapixels)) megapixels = m, custom = false;
            }
            if (ImGui::Selectable("Custom...", custom)) custom = true;
            ImGui::EndCombo();
        }
        if (!custom) photo_side = r.side_for(megapixels);
        if (custom) {
            ImGui::TextUnformatted("Longest side");
            ImGui::SameLine();
            pick_side("##photo", photo_side, r.side_for(MAX_MEGAPIXELS));
        }
        const auto [w, h] = r.dimensions(photo_side);
        ImGui::Text("%d x %d px", w, h);
        ImGui::TextUnformatted(size_text(r, photo_side, transparent && r.by_regions()).c_str());
    }
    static void pick_side(const char* id, int& l, int limit) {
        const auto& e = ImGui::GetStyle();                             // room for four digits and the two buttons, with any font
        ImGui::SetNextItemWidth(ImGui::CalcTextSize("000000").x + 2 * e.FramePadding.x + 2 * (ImGui::GetFrameHeight() + e.ItemInnerSpacing.x));
        ImGui::InputInt(id, &l, 256, 1024);
        l = std::clamp(l, MIN_SIDE, limit);
        ImGui::SameLine();
        ImGui::TextUnformatted("px");
    }

    void open_window() {
        ImGui::SetNextWindowSize(ImVec2(scaled(560), scaled(460)), ImGuiCond_Appearing);
        bool is_open = true;
        if (!ImGui::BeginPopupModal("Open recipe", &is_open)) return;
        if (ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
        ImGui::SetNextItemWidth(-scaled(80));
        const bool enter = ImGui::InputTextWithHint("##path", "Path to a .json or an Eidobrot PNG", path, sizeof path, ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine();
        if ((ImGui::Button("Open") || enter) && path[0]) { open(path); ImGui::CloseCurrentPopup(); }
        ImGui::TextWrapped("%s", folder.u8string().c_str());
        if (ImGui::BeginChild("list", ImVec2(0, 0), ImGuiChildFlags_Borders)) {
            fs::path fresh;
            if (folder.has_parent_path() && ImGui::Selectable("[..]", false, ImGuiSelectableFlags_NoAutoClosePopups)) fresh = folder.parent_path();
            for (auto& a : files)
                if (ImGui::Selectable((a.second ? "[" + a.first + "]" : a.first).c_str(), false, ImGuiSelectableFlags_NoAutoClosePopups)) {
                    const fs::path p = folder / fs::u8path(a.first);
                    if (a.second) fresh = p;
                    else { open(p.u8string()); ImGui::CloseCurrentPopup(); break; }
                }
            if (!fresh.empty()) folder = fresh, list_files();
        }
        ImGui::EndChild();
        ImGui::EndPopup();
    }

    void test_window() {
        ImGui::SetNextWindowSize(ImVec2(scaled(660), 0), ImGuiCond_Appearing);
        bool is_open = true;
        if (!ImGui::BeginPopupModal("Test", &is_open, ImGuiWindowFlags_AlwaysAutoResize)) { test.reset(); return; }
        if (ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
        ImGui::TextWrapped("%s", t->is_gpu() ? ("GPU found: " + t->name()).c_str() : (reason.empty() ? "Using the CPU." : "Using the CPU: " + reason).c_str());
        ImGui::TextUnformatted("Draws two simple fractals and estimates the time for a photo of");
        ImGui::SameLine();
        pick_side("##test", test_side, Recipe{}.side_for(MAX_MEGAPIXELS));
        if (loaded) ImGui::Checkbox("Also estimate the open recipe", &with_recipe);
        if (ImGui::Button("Start")) {
            guarded([&] {
                std::vector<Tracer*> m{t.get()};
                if (t->is_gpu()) { if (!second_tracer) second_tracer = cpu_tracer(threads); m.push_back(second_tracer.get()); }
                test_textures.clear();
                error.clear();
                test = std::make_unique<Test>(m, test_side, quality, loaded && with_recipe ? &r : nullptr, Method(method));
            });
        }
        if (test) {
            ImGui::SameLine();
            ImGui::TextUnformatted(test->what().c_str());
            while (test_textures.size() < test->results.size()) {
                test_textures.emplace_back();
                auto& im = test->results[test_textures.size() - 1].picture;
                if (!im.rgb.empty()) test_textures.back().set(im);
            }
            if (!test_textures.empty() && ImGui::BeginTable("results", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
                const std::string a = std::to_string(Test::SIDE) + " px", b = std::to_string(test->side) + " px (estimated)";
                for (const char* c : {"", "Engine", a.c_str(), b.c_str()}) ImGui::TableSetupColumn(c);
                ImGui::TableHeadersRow();
                for (size_t i = 0; i < test_textures.size(); i++) {
                    auto& m = test->results[i];
                    ImGui::TableNextColumn();
                    if (test_textures[i]) ImGui::Image(test_textures[i].imgui_id(), ImVec2(scaled(64), scaled(64))), ImGui::SameLine();
                    ImGui::TextUnformatted(m.recipe.c_str());
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(m.gpu ? "GPU" : "CPU");
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(duration_text(m.seconds).c_str());
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(duration_text(m.estimated).c_str());
                }
                ImGui::EndTable();
            }
        }
        if (!error.empty()) ImGui::TextWrapped("%s", error.c_str());
        ImGui::EndPopup();
    }

    // ---------------------------------------------------------- canvas
    void zoom(double f, double x, double y) { r.zoom_at(f, x, y); changed(); }

    void nudge(int x, int y) {                                        // a tenth of the photo, or a hundredth
        const double k = ImGui::GetIO().KeyShift ? .01 : .1;
        r.look(x * k, y * k), changed();
    }
    void keys() {
        if (!loaded || ImGui::GetIO().WantTextInput || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup)) return;
        const int x = ImGui::IsKeyPressed(ImGuiKey_RightArrow) - ImGui::IsKeyPressed(ImGuiKey_LeftArrow), y = ImGui::IsKeyPressed(ImGuiKey_DownArrow) - ImGui::IsKeyPressed(ImGuiKey_UpArrow);
        if (x || y) nudge(x, y);
        if (ImGui::IsKeyPressed(ImGuiKey_Equal) || ImGui::IsKeyPressed(ImGuiKey_KeypadAdd)) zoom(1.25, .5, .5);
        if (ImGui::IsKeyPressed(ImGuiKey_Minus) || ImGui::IsKeyPressed(ImGuiKey_KeypadSubtract)) zoom(.8, .5, .5);
    }

    void canvas() {
        const ImVec2 o = ImGui::GetCursorScreenPos(), s = ImGui::GetContentRegionAvail();
        if (!loaded) {
            const char* q = "Drop a recipe here: a .json or an Eidobrot PNG";
            const ImVec2 w = ImGui::CalcTextSize(q);
            ImGui::GetWindowDrawList()->AddText(ImVec2(o.x + (s.x - w.x) / 2, o.y + s.y / 2), ImGui::GetColorU32(ImGuiCol_TextDisabled), q);
            return;
        }
        const float w = std::max(32.f, std::min(s.x, s.y * float(r.aspect))), h = std::max(32.f, w / float(r.aspect));
        const ImVec2 a(o.x + (s.x - w) / 2, o.y + (s.y - h) / 2), b(a.x + w, a.y + h);
        // As many pixels as the screen, up to a limit: on the CPU, smaller so it stays responsive
        const int wanted = std::clamp(int(std::max(w, h) * ImGui::GetIO().DisplayFramebufferScale.x) / 32 * 32, MIN_SIDE, t->is_gpu() ? 1600 : 800);
        if (wanted != side) side = wanted, changed();

        ImGui::SetCursorScreenPos(a);
        ImGui::InvisibleButton("canvas", ImVec2(w, h));
        ImGuiIO& io = ImGui::GetIO();
        const double x = (io.MousePos.x - a.x) / w, y = (io.MousePos.y - a.y) / h;
        if (ImGui::IsItemHovered()) {
            if (io.MouseWheel != 0) zoom(std::exp2(io.MouseWheel / 3.), x, y);
            if (ImGui::IsMouseDoubleClicked(0)) zoom(2, x, y);
        }
        if (ImGui::IsItemActive() && (io.MouseDelta.x != 0 || io.MouseDelta.y != 0)) { r.drag(io.MouseDelta.x / w, io.MouseDelta.y / h); changed(); }

        ImDrawList* l = ImGui::GetWindowDrawList();
        const ImU32 background = ImGui::GetColorU32(ImVec4(float(r.background[0]), float(r.background[1]), float(r.background[2]), 1));
        l->PushClipRect(a, b, true);
        l->AddRectFilled(a, b, background);
        if (has_texture) {                                                // until the new one arrives, the previous one in its place
            auto at = [&](double u, double v) { auto p = in_texture.plane(u, v); auto q = r.fraction(p[0], p[1]); return ImVec2(a.x + float(q[0]) * w, a.y + float(q[1]) * h); };
            l->AddImage(texture.imgui_id(), at(0, 0), at(1, 1));
        }
        l->PopClipRect();
        if (!doubt.empty()) {
            const float width = std::min(w * .8f, scaled(460));
            const ImVec2 size = ImGui::CalcTextSize(doubt.c_str(), nullptr, false, width), at(a.x + (w - size.x) / 2, a.y + (h - size.y) / 2);
            const float m = scaled(14);
            l->AddRectFilled(ImVec2(at.x - m, at.y - m), ImVec2(at.x + size.x + m, at.y + size.y + m), IM_COL32(20, 18, 40, 235), scaled(6));
            l->AddText(nullptr, 0, at, IM_COL32(255, 255, 255, 255), doubt.c_str(), nullptr, width);
        }
        if ((!has_texture && doubt.empty()) || (d && d->progress() < 1)) {
            const float p = d && !pending ? float(d->progress()) : 0;
            l->AddRectFilled(ImVec2(a.x, b.y - scaled(3)), ImVec2(a.x + w * p, b.y), IM_COL32(255, 200, 90, 220));
        }
    }

    void ui_frame() {
        keys();
        const ImGuiViewport* v = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(v->WorkPos);
        ImGui::SetNextWindowSize(v->WorkSize);
        ImGui::Begin("viewer", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
        ImGui::BeginChild("panel", ImVec2(ImGui::GetFontSize() * 22, 0), ImGuiChildFlags_Borders);
        panel();
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("drawing", ImVec2(0, 0), 0, ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoScrollbar);
        canvas();
        ImGui::EndChild();
        ImGui::End();
    }
};

void load_font(float scale) {                                             // the system's own, if present; ImGui's lacks some characters
    std::error_code e;
    for (const char* p : {"/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "/usr/share/fonts/dejavu-sans-fonts/DejaVuSans.ttf", "/usr/share/fonts/TTF/DejaVuSans.ttf",
                          "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf", "C:\\Windows\\Fonts\\segoeui.ttf", "/System/Library/Fonts/Helvetica.ttc"})
        if (fs::exists(p, e) && ImGui::GetIO().Fonts->AddFontFromFileTTF(p, 15 * scale)) return;
    ImGui::GetIO().Fonts->AddFontDefault();
}
}  // namespace

int run_window(const Options& p) {
    Context gl(true, "Eidobrot Recipe Viewer", p.width, p.height);
    if (!gl.window) throw Error(gl.reason + ". Without a window, viewer-min does everything from the terminal");
    glfwSwapInterval(1);
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    float scale = 1;
    glfwGetWindowContentScale(gl.window, &scale, nullptr);
#ifdef __APPLE__
    scale = 1;                                                        // the system already scales there
#endif
    ImGui::GetStyle().ScaleAllSizes(scale);
    load_font(scale);
    {
        App app(gl, p.mode, p.threads, p.quality, p.method);
        glfwSetWindowUserPointer(gl.window, &app);
        glfwSetDropCallback(gl.window, [](GLFWwindow* w, int n, const char** p) { if (n > 0) static_cast<App*>(glfwGetWindowUserPointer(w))->open(p[0]); });
        ImGui_ImplGlfw_InitForOpenGL(gl.window, true);
        ImGui_ImplOpenGL3_Init(gl.compute ? "#version 430" : "#version 330");
        if (p.logo) app.load(logo_recipe(), "eidobrot");
        else if (!p.path.empty()) app.open(p.path);
        app.reframe(p.steps);
        int awake = 3;                                             // a few more frames after each event, so the window settles
        while (!glfwWindowShouldClose(gl.window)) {
            if (app.work()) awake = 3;
            if (awake > 0) glfwPollEvents(), awake--;
            else glfwWaitEventsTimeout(.5), awake = 2;
            ImGui_ImplOpenGL3_NewFrame();
            ImGui_ImplGlfw_NewFrame();
            ImGui::NewFrame();
            app.ui_frame();
            ImGui::Render();
            ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
            glfwSwapBuffers(gl.window);
        }
        glfwSetDropCallback(gl.window, nullptr);
    }
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    return 0;
}

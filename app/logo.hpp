// The Eidobrot logo, drawn from the measurements of assets/logo-dark.svg (an 814 x 128 box).
// It stays sharp at any size and there are no image files to load.
#pragma once
#include <imgui.h>

#include <cmath>

constexpr const char* WEBSITE = "https://eidobrot.enelviento.com";
constexpr float LOGO_WIDTH = 814, LOGO_HEIGHT = 128;

inline void draw_logo(ImDrawList* d, ImVec2 at, float width) {
    const float e = width / LOGO_WIDTH, PI = 3.14159265f;
    const ImU32 light = IM_COL32(0xF1, 0xEF, 0xF7, 255), ember = IM_COL32(0xFF, 0x7A, 0x4D, 255);
    ImVec2 o;
    auto origin = [&](float x, float y) { o = ImVec2(at.x + x * e, at.y + y * e); };
    auto p = [&](float x, float y) { return ImVec2(o.x + x * e, o.y + y * e); };
    auto disc = [&](float x, float y, float r, ImU32 c) { d->AddCircleFilled(p(x, y), r * e, c); };

    origin(158, 119.5f);                                               // the cloud: half a Mandelbrot set with its buds inflated
    for (int i = 0; i <= 140; i++) {
        const float t = PI * float(i) / 140;
        d->PathLineTo(p(112 * (std::cos(t) / 2 - std::cos(2 * t) / 4), -112 * (std::sin(t) / 2 - std::sin(2 * t) / 4)));
    }
    d->PathFillConcave(light);
    for (const auto& [x, r] : {ImVec2(-112, 28), ImVec2(-146.8f, 7.17f)}) d->PathArcTo(p(x, 0), r * e, PI, 2 * PI), d->PathFillConvex(light);
    disc(-14, -72.75f, 25.76f, light), disc(28, -56, 22.4f, light), disc(-53.96f, -59.55f, 19.04f, light);
    for (float x : {-30.f, -2.f}) d->AddEllipseFilled(p(x, -44), ImVec2(6.5f * e, 9.5f * e), ember);

    origin(246, 112);                                                  // the word, in round-capped strokes
    const float g = 15;
    auto line = [&](float x0, float y0, float x1, float y1) { d->AddLine(p(x0, y0), p(x1, y1), light, g * e), disc(x0, y0, g / 2, light), disc(x1, y1, g / 2, light); };
    auto ring = [&](float x) { d->AddCircle(p(x, -33), 33 * e, light, 0, g * e); };
    auto arc = [&](float x, float y, float r, float from, float to) {
        d->PathArcTo(p(x, y), r * e, from, to), d->PathStroke(light, 0, g * e);
        for (float t : {from, to}) disc(x + r * std::cos(t), y + r * std::sin(t), g / 2, light);
    };
    line(0, -33, 66, -33), arc(33, -33, 33, 0.7331f, 2 * PI);           // e
    line(91, -66, 91, 0), disc(91, -98, 10.2f, ember);                // i
    ring(149), line(182, -104, 182, 0);                                 // d
    ring(240);                                                          // o
    ring(331), line(298, -104, 298, 0);                                 // b
    line(389, -66, 389, 0), arc(418, -37, 29, PI, 1.5f * PI);         // r
    ring(470);                                                          // o
    line(541, -92, 541, 0), line(525, -66, 560, -66);                  // t
}

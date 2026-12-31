// The Eidobrot logo, in the measurements of assets/logo-dark.svg (an 840 x 152 box). The cat is a fractal: the outline of eb-dsmmbvdt8z,
// traced in two flat colors. It stays sharp at any size and there are no image files to load.
#pragma once
#include <imgui.h>

#include <cmath>
#include <iterator>

constexpr const char* WEBSITE = "https://eidobrot.enelviento.com";
constexpr float LOGO_WIDTH = 840, LOGO_HEIGHT = 152;

// {x, y} of each corner
constexpr float CAT[] = {
    127.3f, 21.8f, 128.6f, 21.7f, 130.8f, 22.2f, 132.5f, 24.4f, 134.0f, 23.7f, 134.8f, 24.0f, 135.4f, 26.1f, 133.5f, 27.2f, 133.6f,
    28.4f, 134.3f, 29.0f, 136.5f, 28.5f, 138.3f, 28.8f, 140.5f, 27.9f, 141.9f, 27.9f, 143.3f, 28.1f, 146.2f, 29.8f, 148.7f, 29.3f,
    155.9f, 30.0f, 161.3f, 31.3f, 164.2f, 32.8f, 170.0f, 34.6f, 171.4f, 35.9f, 173.6f, 36.3f, 177.2f, 36.4f, 179.3f, 35.9f, 182.6f,
    36.6f, 186.2f, 36.7f, 188.0f, 36.3f, 189.4f, 35.2f, 195.2f, 33.8f, 198.4f, 32.4f, 203.5f, 31.6f, 210.7f, 31.3f, 213.5f, 32.0f,
    217.1f, 30.4f, 219.3f, 30.6f, 221.1f, 31.5f, 223.3f, 31.4f, 225.4f, 32.0f, 226.1f, 31.2f, 226.1f, 30.1f, 224.4f, 29.0f, 224.6f,
    27.6f, 225.3f, 26.9f, 226.1f, 26.8f, 227.6f, 27.5f, 229.0f, 25.5f, 230.8f, 25.2f, 232.3f, 25.1f, 233.6f, 25.8f, 234.3f, 27.9f,
    232.9f, 31.2f, 233.5f, 35.5f, 232.1f, 38.4f, 236.2f, 43.2f, 236.4f, 43.8f, 236.2f, 46.2f, 234.7f, 47.4f, 233.8f, 50.3f, 234.3f,
    52.8f, 236.2f, 54.9f, 236.4f, 67.9f, 236.2f, 69.0f, 232.2f, 72.2f, 230.7f, 75.1f, 229.4f, 75.9f, 227.9f, 76.2f, 227.7f, 78.3f,
    228.0f, 79.8f, 229.5f, 82.3f, 231.2f, 86.6f, 233.5f, 88.1f, 234.8f, 90.1f, 236.2f, 91.0f, 236.3f, 91.7f, 236.4f, 147.8f, 89.3f,
    148.0f, 80.7f, 147.8f, 80.3f, 147.1f, 78.9f, 146.6f, 77.8f, 147.1f, 77.7f, 147.8f, 74.6f, 147.9f, 74.1f, 147.8f, 74.2f, 147.5f,
    75.3f, 145.7f, 75.2f, 144.9f, 72.4f, 142.5f, 69.2f, 141.1f, 65.2f, 141.1f, 62.7f, 140.6f, 61.3f, 139.7f, 60.8f, 138.1f, 62.0f,
    133.4f, 60.3f, 129.8f, 59.5f, 127.0f, 58.7f, 126.1f, 55.9f, 126.1f, 54.1f, 123.6f, 50.1f, 122.1f, 49.4f, 122.3f, 47.0f, 124.8f,
    45.1f, 125.3f, 44.1f, 124.4f, 43.6f, 120.8f, 41.5f, 119.4f, 38.9f, 118.4f, 37.7f, 117.2f, 37.4f, 115.8f, 38.8f, 114.3f, 40.4f,
    111.6f, 41.8f, 111.0f, 44.0f, 111.3f, 44.7f, 110.7f, 44.4f, 107.9f, 43.9f, 107.1f, 41.5f, 106.3f, 39.7f, 106.3f, 38.9f, 108.2f,
    37.5f, 110.0f, 36.1f, 110.9f, 35.0f, 110.9f, 30.9f, 109.3f, 29.2f, 103.2f, 28.5f, 102.8f, 26.3f, 103.3f, 25.3f, 102.8f, 24.7f,
    102.1f, 24.7f, 101.0f, 25.3f, 100.2f, 27.1f, 99.4f, 28.9f, 99.6f, 29.6f, 98.7f, 29.8f, 97.4f, 29.6f, 96.7f, 26.4f, 93.8f, 26.4f,
    92.4f, 27.6f, 90.6f, 27.4f, 89.9f, 25.6f, 90.8f, 24.2f, 90.4f, 21.2f, 86.6f, 20.8f, 84.1f, 19.0f, 81.9f, 16.7f, 70.1f, 18.7f, 64.7f,
    18.6f, 60.3f, 18.9f, 58.2f, 18.0f, 54.9f, 18.3f, 52.8f, 17.8f, 51.3f, 19.5f, 46.7f, 18.8f, 45.3f, 17.3f, 44.1f, 13.7f, 44.7f, 11.9f,
    43.4f, 12.1f, 42.3f, 14.2f, 39.8f, 14.1f, 35.8f, 15.5f, 35.2f, 17.7f, 35.4f, 19.4f, 36.6f, 20.9f, 39.1f, 22.0f, 39.6f, 23.1f, 39.2f,
    26.3f, 36.0f, 27.8f, 35.3f, 29.2f, 35.3f, 31.7f, 36.4f, 33.3f, 38.0f, 34.5f, 40.2f, 37.5f, 41.6f, 38.4f, 42.7f, 38.7f, 43.8f, 38.5f,
    49.2f, 39.1f, 52.4f, 42.1f, 57.8f, 44.3f, 60.6f, 45.8f, 61.1f, 49.4f, 60.5f, 52.3f, 62.8f, 54.4f, 63.4f, 56.6f, 63.1f, 58.7f, 61.2f,
    59.8f, 61.4f, 60.6f, 62.1f, 61.6f, 66.8f, 61.1f, 69.3f, 62.7f, 74.4f, 62.8f, 75.8f, 63.4f, 76.5f, 65.1f, 77.3f, 66.4f, 78.7f, 67.0f,
    78.8f, 68.8f, 77.9f, 72.8f, 77.9f, 73.3f, 78.7f, 73.1f, 81.6f, 74.1f, 81.6f, 74.9f, 80.5f, 75.5f, 77.6f, 76.4f, 75.5f, 77.5f, 75.0f,
    80.0f, 77.1f, 82.2f, 80.9f, 84.4f, 83.4f, 84.7f, 86.3f, 85.7f, 87.8f, 90.1f, 89.2f, 91.5f, 88.6f, 92.6f, 88.8f, 94.7f, 91.8f, 96.5f,
    90.4f, 99.1f, 89.8f, 101.9f, 90.7f, 105.2f, 90.6f, 108.1f, 92.3f, 110.2f, 90.8f, 114.1f, 90.6f, 118.5f, 87.6f, 120.7f, 86.6f,
    122.3f, 84.5f, 125.0f, 83.0f, 126.5f, 79.4f, 128.7f, 75.8f, 128.7f, 72.9f, 126.3f, 71.9f, 124.7f, 68.6f, 120.8f, 65.0f, 119.9f,
    64.9f, 118.9f, 65.5f, 118.2f, 67.5f, 117.1f, 68.6f, 115.6f, 68.2f, 115.0f, 67.2f, 115.3f, 66.1f, 116.9f, 64.3f, 117.5f, 61.4f,
    118.7f, 58.5f, 121.2f, 56.7f, 121.7f, 56.0f, 121.7f, 54.9f, 120.4f, 53.1f, 120.4f, 52.4f, 123.7f, 49.5f, 124.3f, 48.1f, 124.6f,
    46.3f, 123.9f, 43.8f, 122.8f, 42.7f, 121.0f, 41.9f, 120.8f, 41.3f, 121.5f, 40.2f, 123.9f, 38.4f, 127.2f, 34.8f, 126.0f, 32.6f,
    125.9f, 31.2f, 126.7f, 27.6f, 125.6f, 24.3f, 126.2f, 22.5f
};
constexpr float LEFT_EYE[] = {
    158.8f, 72.9f, 154.5f, 73.9f, 153.1f, 74.9f, 152.3f, 74.1f, 151.3f, 73.8f, 147.2f, 78.3f, 146.4f, 79.8f, 146.1f, 81.2f, 146.0f,
    84.8f, 146.5f, 86.3f, 146.1f, 88.1f, 149.5f, 93.8f, 150.2f, 93.8f, 151.6f, 92.4f, 154.5f, 94.8f, 155.9f, 95.4f, 158.5f, 94.7f,
    159.9f, 93.6f, 161.0f, 91.3f, 160.8f, 87.0f, 160.5f, 86.6f, 160.1f, 83.7f, 163.1f, 82.5f, 163.7f, 83.0f, 164.0f, 85.5f, 164.0f,
    88.8f, 164.6f, 89.2f, 166.4f, 89.2f, 167.8f, 88.5f, 169.6f, 86.6f, 170.3f, 82.7f, 169.5f, 80.9f, 167.3f, 80.1f, 166.6f, 77.6f,
    164.6f, 75.6f, 159.9f, 72.9f
};
constexpr float RIGHT_EYE[] = {
    196.6f, 74.2f, 192.3f, 76.3f, 190.5f, 77.7f, 189.5f, 79.1f, 189.1f, 80.8f, 186.6f, 81.6f, 185.8f, 83.4f, 186.3f, 87.3f, 188.3f,
    89.6f, 190.5f, 90.1f, 191.2f, 90.1f, 191.8f, 89.5f, 191.8f, 87.0f, 192.7f, 83.9f, 193.4f, 83.6f, 195.7f, 84.8f, 195.7f, 86.6f,
    195.0f, 88.4f, 194.6f, 92.4f, 195.0f, 94.2f, 195.9f, 95.3f, 197.0f, 96.1f, 199.5f, 96.9f, 203.8f, 94.1f, 205.3f, 95.6f, 206.0f,
    95.6f, 209.6f, 90.2f, 209.4f, 88.4f, 209.9f, 87.0f, 210.0f, 83.4f, 209.3f, 80.5f, 205.3f, 75.5f, 203.5f, 76.5f, 202.4f, 75.6f,
    198.1f, 74.2f
};

inline void draw_logo(ImDrawList* d, ImVec2 at, float width) {
    const float e = width / LOGO_WIDTH, PI = 3.14159265f;
    const ImU32 light = IM_COL32(0xF1, 0xEF, 0xF7, 255), ember = IM_COL32(0xFF, 0x7A, 0x4D, 255), night = IM_COL32(0x15, 0x13, 0x2B, 255);
    ImVec2 o;
    auto origin = [&](float x, float y) { o = ImVec2(at.x + x * e, at.y + y * e); };
    auto p = [&](float x, float y) { return ImVec2(o.x + x * e, o.y + y * e); };
    auto disc = [&](float x, float y, float r, ImU32 c) { d->AddCircleFilled(p(x, y), r * e, c); };

    auto shape = [&](const auto& points, ImU32 color) {
        for (size_t i = 0; i < std::size(points); i += 2) d->PathLineTo(p(points[i], points[i + 1]));
        d->PathFillConcave(color);
    };
    origin(0, 0);                                                      // the cat, and its eyes on top
    shape(CAT, ember), shape(LEFT_EYE, night), shape(RIGHT_EYE, night);

    origin(272, 141);                                                  // the word, in round-capped strokes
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

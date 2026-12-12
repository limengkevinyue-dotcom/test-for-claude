#pragma once
// Colour maps used to colour particles by a physical quantity.

#include <algorithm>
#include <cmath>
#include <vector>

namespace Studio {

struct Rgb {
    float r, g, b;
};

struct Palette {
    const char* name;
    std::vector<Rgb> stops;  ///< evenly spaced from 0 to 1

    Rgb sample(float t) const {
        t = std::min(std::max(t, 0.f), 1.f) * float(stops.size() - 1);
        const int i = std::min(int(t), int(stops.size()) - 2);
        const float f = t - float(i);
        const Rgb& a = stops[i];
        const Rgb& b = stops[i + 1];
        return { a.r + (b.r - a.r) * f, a.g + (b.g - a.g) * f, a.b + (b.b - a.b) * f };
    }
};

inline const std::vector<Palette>& palettes() {
    static const std::vector<Palette> list = {
        { "Ember", { { 0.10f, 0.03f, 0.20f }, { 0.45f, 0.06f, 0.35f }, { 0.85f, 0.20f, 0.20f },
                       { 1.00f, 0.55f, 0.10f }, { 1.00f, 0.90f, 0.45f }, { 1.00f, 1.00f, 0.92f } } },
        { "Nebula", { { 0.05f, 0.05f, 0.30f }, { 0.20f, 0.20f, 0.85f }, { 0.55f, 0.25f, 0.95f },
                        { 0.95f, 0.35f, 0.75f }, { 1.00f, 0.75f, 0.70f } } },
        { "Glacier", { { 0.02f, 0.08f, 0.20f }, { 0.05f, 0.30f, 0.55f }, { 0.15f, 0.65f, 0.85f },
                         { 0.60f, 0.90f, 0.98f }, { 0.97f, 1.00f, 1.00f } } },
        { "Aurora", { { 0.05f, 0.10f, 0.25f }, { 0.05f, 0.45f, 0.55f }, { 0.15f, 0.80f, 0.45f },
                        { 0.80f, 0.95f, 0.35f }, { 1.00f, 0.95f, 0.80f } } },
        { "Spectral", { { 0.30f, 0.20f, 0.85f }, { 0.20f, 0.60f, 0.95f }, { 0.30f, 0.85f, 0.55f },
                          { 0.95f, 0.90f, 0.30f }, { 0.98f, 0.50f, 0.20f }, { 0.90f, 0.15f, 0.20f } } },
        { "Mono", { { 0.25f, 0.27f, 0.32f }, { 0.95f, 0.97f, 1.00f } } },
    };
    return list;
}

/// Distinct colours for categorical data (body index).
inline Rgb categorical(int i) {
    static const Rgb c[] = {
        { 0.95f, 0.55f, 0.20f }, { 0.30f, 0.70f, 1.00f }, { 0.55f, 0.90f, 0.40f }, { 0.95f, 0.35f, 0.55f },
        { 0.80f, 0.60f, 1.00f }, { 1.00f, 0.88f, 0.35f }, { 0.35f, 0.95f, 0.85f }, { 0.95f, 0.95f, 0.95f },
    };
    return c[((i % 8) + 8) % 8];
}

} // namespace Studio

#pragma once
// Shared look-and-feel helpers for the Studio panels.

#include "imgui.h"

#include <cmath>
#include <cstdio>
#include <string>

namespace Studio {

inline const ImVec4 kAccent(0.24f, 0.78f, 0.90f, 1.00f);
inline const ImVec4 kAccentDim(0.24f, 0.78f, 0.90f, 0.45f);
inline const ImVec4 kText(0.86f, 0.90f, 0.96f, 1.00f);
inline const ImVec4 kTextDim(0.55f, 0.62f, 0.72f, 1.00f);
inline const ImVec4 kWarn(1.00f, 0.62f, 0.35f, 1.00f);

inline ImFont* gFontBody = nullptr;
inline ImFont* gFontLarge = nullptr;
inline ImFont* gFontSmall = nullptr;

inline bool accentButton(const char* label, ImVec2 size) {
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.13f, 0.55f, 0.68f, 0.95f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.18f, 0.66f, 0.80f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.24f, 0.78f, 0.90f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.98f, 1.0f, 1.0f, 1.0f));
    const bool r = ImGui::Button(label, size);
    ImGui::PopStyleColor(4);
    return r;
}

inline std::string formatTime(double t) {
    char buf[64];
    const double a = std::fabs(t);
    if (a < 120.0) {
        std::snprintf(buf, sizeof(buf), "%.2f s", t);
    } else if (a < 7200.0) {
        std::snprintf(buf, sizeof(buf), "%.1f min", t / 60.0);
    } else if (a < 2.0 * 86400.0) {
        std::snprintf(buf, sizeof(buf), "%.2f h", t / 3600.0);
    } else if (a < 2.0 * 3.15576e7) {
        std::snprintf(buf, sizeof(buf), "%.1f days", t / 86400.0);
    } else {
        std::snprintf(buf, sizeof(buf), "%.3g yr", t / 3.15576e7);
    }
    return buf;
}

} // namespace Studio

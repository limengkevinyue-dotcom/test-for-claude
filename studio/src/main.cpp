// OpenSPH Studio: a native Linux front end for the OpenSPH simulation engine.
// Dear ImGui interface + OpenGL particle renderer; OpenSPH does the physics.

#include "Editor.h"
#include "Palette.h"
#include "Renderer.h"
#include "Simulation.h"
#include "Ui.h"

#include <GL/glew.h>
#include <GLFW/glfw3.h>

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#ifndef STUDIO_VERSION
#define STUDIO_VERSION "dev"
#endif

using namespace Studio;

namespace {

// ------------------------------------------------------------------ options

struct Options {
    int scenario = 0;
    int particles = -1;
    bool autostart = false;
    const char* snapshotPath = nullptr;  ///< write a PPM screenshot and quit
    double snapshotAfter = 10.0;         ///< seconds of wallclock after start
    int style = -1;
    int width = 1600, height = 900;
    bool sandbox = false;
    const char* scenePath = nullptr;
    int example = -1;
};

void usage() {
    std::printf(
        "Usage: opensph-studio [options]\n"
        "  --scenario N        scenario index to select (0-%d)\n"
        "  --particles N       particle count\n"
        "  --start             start the selected scenario (or sandbox scene) immediately\n"
        "  --sandbox           open the sandbox editor\n"
        "  --scene FILE        open a saved sandbox scene\n"
        "  --example N         open sandbox example N (0-%d)\n"
        "  --style glow|spheres\n"
        "  --size WxH          initial window size\n"
        "  --screenshot FILE   save a PPM screenshot after --after seconds and exit\n"
        "  --after S           seconds to wait before the screenshot (default 10)\n",
        int(scenarios().size()) - 1, exampleCount() - 1);
}

bool parseOptions(int argc, char** argv, Options& o) {
    for (int i = 1; i < argc; ++i) {
        auto next = [&](const char* name) -> const char* {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "missing value for %s\n", name);
                std::exit(2);
            }
            return argv[++i];
        };
        if (!std::strcmp(argv[i], "--scenario")) {
            o.scenario = std::atoi(next("--scenario"));
        } else if (!std::strcmp(argv[i], "--particles")) {
            o.particles = std::atoi(next("--particles"));
        } else if (!std::strcmp(argv[i], "--sandbox")) {
            o.sandbox = true;
        } else if (!std::strcmp(argv[i], "--scene")) {
            o.scenePath = next("--scene");
            o.sandbox = true;
        } else if (!std::strcmp(argv[i], "--example")) {
            o.example = std::atoi(next("--example"));
            o.sandbox = true;
        } else if (!std::strcmp(argv[i], "--start")) {
            o.autostart = true;
        } else if (!std::strcmp(argv[i], "--style")) {
            o.style = std::strcmp(next("--style"), "spheres") == 0 ? 1 : 0;
        } else if (!std::strcmp(argv[i], "--size")) {
            std::sscanf(next("--size"), "%dx%d", &o.width, &o.height);
        } else if (!std::strcmp(argv[i], "--screenshot")) {
            o.snapshotPath = next("--screenshot");
        } else if (!std::strcmp(argv[i], "--after")) {
            o.snapshotAfter = std::atof(next("--after"));
        } else if (!std::strcmp(argv[i], "--help") || !std::strcmp(argv[i], "-h")) {
            usage();
            return false;
        } else if (!std::strcmp(argv[i], "--version")) {
            std::printf("opensph-studio %s\n", STUDIO_VERSION);
            return false;
        } else {
            std::fprintf(stderr, "unknown option %s\n", argv[i]);
            usage();
            std::exit(2);
        }
    }
    o.scenario = std::max(0, std::min(o.scenario, int(scenarios().size()) - 1));
    return true;
}

// ------------------------------------------------------------------ theme

void applyTheme(float scale) {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 10.f;
    s.ChildRounding = 8.f;
    s.FrameRounding = 6.f;
    s.PopupRounding = 8.f;
    s.GrabRounding = 6.f;
    s.TabRounding = 6.f;
    s.ScrollbarRounding = 8.f;
    s.WindowBorderSize = 1.f;
    s.FrameBorderSize = 0.f;
    s.WindowPadding = ImVec2(14, 12);
    s.FramePadding = ImVec2(10, 6);
    s.ItemSpacing = ImVec2(10, 8);
    s.ItemInnerSpacing = ImVec2(8, 6);
    s.GrabMinSize = 12.f;
    s.ScrollbarSize = 12.f;
    s.WindowTitleAlign = ImVec2(0.0f, 0.5f);
    s.SeparatorTextBorderSize = 1.f;

    ImVec4* c = s.Colors;
    c[ImGuiCol_Text] = kText;
    c[ImGuiCol_TextDisabled] = kTextDim;
    c[ImGuiCol_WindowBg] = ImVec4(0.05f, 0.07f, 0.11f, 0.82f);
    c[ImGuiCol_ChildBg] = ImVec4(0.08f, 0.10f, 0.15f, 0.60f);
    c[ImGuiCol_PopupBg] = ImVec4(0.06f, 0.08f, 0.12f, 0.96f);
    c[ImGuiCol_Border] = ImVec4(0.35f, 0.55f, 0.75f, 0.22f);
    c[ImGuiCol_FrameBg] = ImVec4(0.12f, 0.16f, 0.23f, 0.80f);
    c[ImGuiCol_FrameBgHovered] = ImVec4(0.16f, 0.24f, 0.34f, 0.90f);
    c[ImGuiCol_FrameBgActive] = ImVec4(0.18f, 0.30f, 0.42f, 1.00f);
    c[ImGuiCol_TitleBg] = ImVec4(0.05f, 0.07f, 0.11f, 0.90f);
    c[ImGuiCol_TitleBgActive] = ImVec4(0.07f, 0.11f, 0.17f, 0.95f);
    c[ImGuiCol_MenuBarBg] = ImVec4(0.04f, 0.05f, 0.09f, 0.92f);
    c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ScrollbarGrab] = ImVec4(0.30f, 0.40f, 0.52f, 0.60f);
    c[ImGuiCol_CheckMark] = kAccent;
    c[ImGuiCol_SliderGrab] = kAccent;
    c[ImGuiCol_SliderGrabActive] = ImVec4(0.55f, 0.92f, 1.0f, 1.0f);
    c[ImGuiCol_Button] = ImVec4(0.14f, 0.20f, 0.29f, 0.90f);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.18f, 0.32f, 0.44f, 1.00f);
    c[ImGuiCol_ButtonActive] = ImVec4(0.20f, 0.45f, 0.58f, 1.00f);
    c[ImGuiCol_Header] = ImVec4(0.16f, 0.30f, 0.42f, 0.70f);
    c[ImGuiCol_HeaderHovered] = ImVec4(0.18f, 0.36f, 0.50f, 0.85f);
    c[ImGuiCol_HeaderActive] = ImVec4(0.20f, 0.45f, 0.58f, 1.00f);
    c[ImGuiCol_Separator] = ImVec4(0.35f, 0.55f, 0.75f, 0.25f);
    c[ImGuiCol_PlotHistogram] = kAccent;
    c[ImGuiCol_Tab] = ImVec4(0.10f, 0.14f, 0.20f, 0.90f);
    c[ImGuiCol_TabHovered] = ImVec4(0.18f, 0.36f, 0.50f, 1.0f);
    c[ImGuiCol_TabSelected] = ImVec4(0.16f, 0.30f, 0.42f, 1.0f);
    c[ImGuiCol_TextSelectedBg] = kAccentDim;
    c[ImGuiCol_ModalWindowDimBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.55f);
    s.ScaleAllSizes(scale);
}

void loadFonts(float scale) {
    ImGuiIO& io = ImGui::GetIO();
    const char* candidates[] = {
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/TTF/DejaVuSans.ttf",
    };
    for (const char* path : candidates) {
        if (FILE* f = std::fopen(path, "rb")) {
            std::fclose(f);
            gFontBody = io.Fonts->AddFontFromFileTTF(path, 16.f * scale);
            gFontSmall = io.Fonts->AddFontFromFileTTF(path, 13.f * scale);
            gFontLarge = io.Fonts->AddFontFromFileTTF(path, 30.f * scale);
            return;
        }
    }
    ImFontConfig cfg;
    cfg.SizePixels = 13.f * scale;
    gFontBody = gFontSmall = gFontLarge = io.Fonts->AddFontDefault(&cfg);
}

// ------------------------------------------------------------------ formatting

std::string formatValue(double v) {
    char buf[32];
    const double a = std::fabs(v);
    if (a != 0.0 && (a < 1e-2 || a >= 1e5)) {
        std::snprintf(buf, sizeof(buf), "%.2e", v);
    } else {
        std::snprintf(buf, sizeof(buf), "%.3g", v);
    }
    return buf;
}

// ------------------------------------------------------------------ app state

struct ColorSettings {
    Field field = Field::Speed;
    int palette = 0;
    bool logScale = false;
    bool autoRange = true;
    float range[2] = { 0.f, 1.f };
};

/// Recorded frames of the current run, for scrubbing back through it.
struct History {
    std::vector<Snapshot> frames;
    std::size_t bytes = 0;
    std::size_t limit = std::size_t(768) << 20;
    int stride = 1;
    int counter = 0;

    static std::size_t sizeOf(const Snapshot& s) {
        std::size_t n = s.pos.size();
        for (const auto& f : s.fields) {
            n += f.size();
        }
        return n * sizeof(float) + sizeof(Snapshot);
    }
    void clear() {
        frames.clear();
        bytes = 0;
        stride = 1;
        counter = 0;
    }
    void add(const Snapshot& s) {
        if (s.count() == 0 || (counter++ % stride) != 0) {
            return;
        }
        frames.push_back(s);
        bytes += sizeOf(s);
        if (bytes > limit && frames.size() > 4) {
            // thin out: keep every other frame and record half as often from now on
            std::vector<Snapshot> kept;
            bytes = 0;
            for (std::size_t i = 0; i < frames.size(); i += 2) {
                bytes += sizeOf(frames[i]);
                kept.push_back(std::move(frames[i]));
            }
            frames.swap(kept);
            stride *= 2;
        }
    }
};

enum class Follow { None = 0, CentreOfMass = 1, Body = 2 };

struct App {
    Options opt;
    Editor editor;
    bool sandbox = false;   ///< left panel shows the sandbox editor
    bool editing = true;    ///< sandbox: editing the scene (no run on screen)
    bool editorMouse = false;
    bool particlesShown = true;
    History history;
    int replay = -1;        ///< history frame on screen, -1 for live
    bool replayPlaying = false;
    float replayFps = 30.f;
    double replayClock = 0.0;
    Snapshot live;
    Follow follow = Follow::None;
    int followBody = 0;
    GLFWwindow* window = nullptr;
    Renderer renderer;
    Simulation sim;
    Camera camera;
    RenderSettings render;
    ColorSettings color;

    Snapshot snap;
    std::uint64_t snapVersion = 0;
    bool needRecolor = false;
    bool frameOnNext = false;
    bool autoFrame = true;  ///< camera follows the particles until the user takes over
    struct {
        bool valid = false;
        float target[3];
        float distance;
    } goal;
    int lastStage = -1;
    std::vector<float> rgb;

    int scenario = 0;
    int particles = 10000;
    bool overrideDuration = false;
    float duration = 100.f;
    int runningScenario = -1;

    bool showUi = true;
    bool showScenario = true;
    bool showAppearance = true;
    bool showHelp = false;
    bool showAbout = false;
    bool autoOrbit = false;
    float orbitSpeed = 0.15f;
    float uiScale = 1.f;
    bool styleForced = false;  ///< --style given on the command line
    int sandboxTabRequest = -1;  ///< select a tab programmatically (0 scenarios, 1 sandbox)
};

const char* stateName(RunState s) {
    switch (s) {
    case RunState::Idle:
        return "Ready";
    case RunState::Preparing:
        return "Preparing";
    case RunState::Running:
        return "Running";
    case RunState::Paused:
        return "Paused";
    case RunState::Finished:
        return "Finished";
    case RunState::Failed:
        return "Failed";
    }
    return "";
}

void resetView(App& app) {
    app.frameOnNext = true;
    app.autoFrame = true;
    app.goal.valid = false;
    app.snap = Snapshot{};
    app.live = Snapshot{};
    app.history.clear();
    app.replay = -1;
    app.replayPlaying = false;
    app.lastStage = -1;
    app.renderer.upload({}, {});
}

void startSceneRun(App& app) {
    if (app.editor.scene.bodies.empty()) {
        return;
    }
    if (!app.styleForced) {
        app.render.style = Style::Spheres;
    }
    app.render.particleScale = 0.5f;
    app.render.intensity = 1.f;
    app.color.field = Field::Body;
    app.color.autoRange = true;
    app.sim.startScene(app.editor.scene);
    app.runningScenario = -2;
    app.editing = false;
    resetView(app);
    // start from the editor's view of the scene, then let auto-framing take over
    app.editor.frame(app.camera);
    app.frameOnNext = false;
}

void backToEditor(App& app) {
    app.sim.stop();
    app.editing = true;
    app.runningScenario = -1;
    resetView(app);
}

void startRun(App& app) {
    if (app.sandbox) {
        startSceneRun(app);
        return;
    }
    const Scenario& sc = scenarios()[app.scenario];
    if (!app.styleForced) {
        app.render.style = Style(sc.style);
    }
    app.render.particleScale = sc.size;
    app.render.intensity = sc.brightness;
    app.sim.start(app.scenario, app.particles, app.overrideDuration ? double(app.duration) : 0.0);
    app.runningScenario = app.scenario;
    resetView(app);
}

/// Median position of the particles of one body (robust when it breaks up).
bool bodyCentre(const Snapshot& s, int flag, float out[3]) {
    if (!s.hasField[int(Field::Body)]) {
        return false;
    }
    const std::vector<float>& f = s.fields[int(Field::Body)];
    std::vector<float> c[3];
    for (std::size_t i = 0; i < s.count(); ++i) {
        if (int(f[i]) == flag) {
            for (int k = 0; k < 3; ++k) {
                c[k].push_back(s.pos[4 * i + k]);
            }
        }
    }
    if (c[0].empty()) {
        return false;
    }
    for (int k = 0; k < 3; ++k) {
        std::nth_element(c[k].begin(), c[k].begin() + c[k].size() / 2, c[k].end());
        out[k] = c[k][c[k].size() / 2];
    }
    return true;
}

int bodyCount(const Snapshot& s) {
    if (!s.hasField[int(Field::Body)]) {
        return 0;
    }
    int n = 0;
    for (float v : s.fields[int(Field::Body)]) {
        n = std::max(n, int(v) + 1);
    }
    return std::min(n, 64);
}

/// Computes a camera target and distance that keep most particles in view.
bool computeFraming(App& app, float target[3], float& distance) {
    const std::size_t n = app.snap.count();
    if (n == 0) {
        return false;
    }
    // centre on the median position, size on the 75th percentile distance (robust to sparse halos)
    std::vector<float> coord(n);
    float centre[3];
    for (int k = 0; k < 3; ++k) {
        for (std::size_t i = 0; i < n; ++i) {
            coord[i] = app.snap.pos[4 * i + k];
        }
        std::nth_element(coord.begin(), coord.begin() + n / 2, coord.end());
        centre[k] = coord[n / 2];
    }
    for (std::size_t i = 0; i < n; ++i) {
        const float dx = app.snap.pos[4 * i] - centre[0], dy = app.snap.pos[4 * i + 1] - centre[1],
                    dz = app.snap.pos[4 * i + 2] - centre[2];
        coord[i] = std::sqrt(dx * dx + dy * dy + dz * dz) + app.snap.pos[4 * i + 3];
    }
    const std::size_t p = std::min(n - 1, n * 3 / 4);
    std::nth_element(coord.begin(), coord.begin() + p, coord.end());
    const float radius = std::max(coord[p], 1e-6f);
    if (std::getenv("STUDIO_DEBUG")) {
        float hmin = 1e30f, hmax = 0.f;
        for (std::size_t i = 0; i < n; ++i) {
            hmin = std::min(hmin, app.snap.pos[4 * i + 3]);
            hmax = std::max(hmax, app.snap.pos[4 * i + 3]);
        }
        std::fprintf(stderr, "frame: n=%zu centre=(%g %g %g) r75=%g h=[%g %g] stage=%d\n", n, centre[0],
            centre[1], centre[2], coord[p], hmin, hmax, app.sim.stageIndex());
    }
    std::copy(centre, centre + 3, target);
    distance = radius / std::tan(app.camera.fovy * 0.5f) * 1.6f;
    return true;
}

void frameAll(App& app) {
    float t[3], d;
    if (computeFraming(app, t, d)) {
        std::copy(t, t + 3, app.camera.target);
        app.camera.distance = d;
        app.goal.valid = false;
    }
}

void centerOfMass(const Snapshot& s, float out[3]) {
    const std::size_t n = s.count();
    double c[3] = { 0, 0, 0 };
    for (std::size_t i = 0; i < n; ++i) {
        for (int k = 0; k < 3; ++k) {
            c[k] += s.pos[4 * i + k];
        }
    }
    for (int k = 0; k < 3; ++k) {
        out[k] = n ? float(c[k] / double(n)) : 0.f;
    }
}

/// Picks a field that exists in the snapshot if the chosen one does not.
void ensureFieldAvailable(App& app) {
    if (app.snap.count() == 0 || app.snap.hasField[int(app.color.field)]) {
        return;
    }
    for (Field f : { Field::Speed, Field::Body, Field::Density, Field::Damage, Field::Energy }) {
        if (app.snap.hasField[int(f)]) {
            app.color.field = f;
            app.color.autoRange = true;
            return;
        }
    }
}

void recolor(App& app) {
    const std::size_t n = app.snap.count();
    app.rgb.assign(3 * n, 0.8f);
    if (n == 0) {
        return;
    }
    ensureFieldAvailable(app);
    const int fi = int(app.color.field);
    if (!app.snap.hasField[fi]) {
        return;
    }
    const std::vector<float>& v = app.snap.fields[fi];
    const bool log = app.color.logScale && app.color.field != Field::Body && app.color.field != Field::Damage;
    auto transform = [log](float x) { return log ? std::log10(std::max(x, 1e-30f)) : x; };

    if (app.color.field == Field::Body) {
        for (std::size_t i = 0; i < n; ++i) {
            const Rgb c = categorical(int(v[i]));
            app.rgb[3 * i] = c.r, app.rgb[3 * i + 1] = c.g, app.rgb[3 * i + 2] = c.b;
        }
        return;
    }
    if (app.color.autoRange) {
        if (app.color.field == Field::Damage) {
            app.color.range[0] = 0.f, app.color.range[1] = 1.f;
        } else {
            std::vector<float> sorted(n);
            for (std::size_t i = 0; i < n; ++i) {
                sorted[i] = transform(v[i]);
            }
            const std::size_t lo = n / 50, hi = std::min(n - 1, n - 1 - n / 50);
            std::nth_element(sorted.begin(), sorted.begin() + lo, sorted.end());
            const float a = sorted[lo];
            std::nth_element(sorted.begin(), sorted.begin() + hi, sorted.end());
            const float b = sorted[hi];
            app.color.range[0] = a;
            app.color.range[1] = b > a ? b : a + 1e-6f;
        }
    }
    const Palette& pal = palettes()[app.color.palette];
    const float a = app.color.range[0], span = std::max(app.color.range[1] - a, 1e-30f);
    for (std::size_t i = 0; i < n; ++i) {
        const Rgb c = pal.sample((transform(v[i]) - a) / span);
        app.rgb[3 * i] = c.r, app.rgb[3 * i + 1] = c.g, app.rgb[3 * i + 2] = c.b;
    }
}

// ------------------------------------------------------------------ UI panels

void paletteStrip(const Palette& pal, ImVec2 size) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const int steps = 48;
    for (int i = 0; i < steps; ++i) {
        const Rgb a = pal.sample(float(i) / steps), b = pal.sample(float(i + 1) / steps);
        const float x0 = p.x + size.x * float(i) / steps, x1 = p.x + size.x * float(i + 1) / steps;
        dl->AddRectFilledMultiColor(ImVec2(x0, p.y), ImVec2(x1, p.y + size.y),
            ImGui::GetColorU32(ImVec4(a.r, a.g, a.b, 1)), ImGui::GetColorU32(ImVec4(b.r, b.g, b.b, 1)),
            ImGui::GetColorU32(ImVec4(b.r, b.g, b.b, 1)), ImGui::GetColorU32(ImVec4(a.r, a.g, a.b, 1)));
    }
    dl->AddRect(p, ImVec2(p.x + size.x, p.y + size.y), ImGui::GetColorU32(ImGuiCol_Border), 3.f);
    ImGui::Dummy(size);
}

void menuBar(App& app) {
    if (!ImGui::BeginMainMenuBar()) {
        return;
    }
    ImGui::PushStyleColor(ImGuiCol_Text, kAccent);
    ImGui::TextUnformatted("OpenSPH Studio");
    ImGui::PopStyleColor();
    ImGui::Separator();
    const RunState st = app.sim.state();
    const bool active = st == RunState::Running || st == RunState::Paused || st == RunState::Preparing;
    if (ImGui::BeginMenu("Simulation")) {
        if (ImGui::MenuItem(app.sandbox ? "Run sandbox scene" : "Launch selected scenario", "Enter")) {
            startRun(app);
        }
        if (ImGui::MenuItem("Back to editor", nullptr, false, app.sandbox && !app.editing)) {
            backToEditor(app);
        }
        if (ImGui::MenuItem(st == RunState::Paused ? "Resume" : "Pause", "Space", false,
                st == RunState::Running || st == RunState::Paused)) {
            app.sim.pause(st != RunState::Paused);
        }
        if (ImGui::MenuItem("Stop", "Esc", false, active)) {
            app.sim.stop();
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Quit", "Ctrl+Q")) {
            glfwSetWindowShouldClose(app.window, 1);
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("View")) {
        if (ImGui::MenuItem("Scenarios", nullptr, !app.sandbox)) {
            app.sandbox = false;
        }
        if (ImGui::MenuItem("Sandbox editor", nullptr, app.sandbox)) {
            app.sandbox = true;
        }
        ImGui::Separator();
        ImGui::MenuItem("Left panel", nullptr, &app.showScenario);
        ImGui::MenuItem("Appearance panel", nullptr, &app.showAppearance);
        ImGui::MenuItem("Show interface", "Tab", &app.showUi);
        ImGui::Separator();
        if (ImGui::MenuItem("Frame all particles", "F")) {
            frameAll(app);
        }
        ImGui::MenuItem("Auto-frame camera", "A", &app.autoFrame);
        ImGui::MenuItem("Auto-orbit camera", "O", &app.autoOrbit);
        if (ImGui::MenuItem("Follow centre of mass", nullptr, app.follow == Follow::CentreOfMass)) {
            app.follow = app.follow == Follow::CentreOfMass ? Follow::None : Follow::CentreOfMass;
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Help")) {
        if (ImGui::MenuItem("Controls", "H")) {
            app.showHelp = true;
        }
        if (ImGui::MenuItem("About")) {
            app.showAbout = true;
        }
        ImGui::EndMenu();
    }
    // right-aligned run status pill
    const char* status = stateName(st);
    const float w = ImGui::CalcTextSize(status).x + 28.f;
    ImGui::SameLine(ImGui::GetWindowWidth() - w - 10.f);
    const ImVec4 col = st == RunState::Running ? ImVec4(0.35f, 0.90f, 0.55f, 1)
                       : st == RunState::Failed ? ImVec4(1.0f, 0.40f, 0.40f, 1)
                       : st == RunState::Paused ? ImVec4(1.0f, 0.80f, 0.35f, 1)
                                                : kTextDim;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float cy = ImGui::GetWindowPos().y + ImGui::GetWindowHeight() * 0.5f;
    dl->AddCircleFilled(ImVec2(p.x + 6.f, cy), 4.5f, ImGui::GetColorU32(col));
    ImGui::SetCursorScreenPos(ImVec2(p.x + 16.f, p.y));
    ImGui::TextColored(col, "%s", status);
    ImGui::EndMainMenuBar();
}

void scenarioPanel(App& app, float top, float bottom) {
    const float w = 340.f * app.uiScale;
    ImGui::SetNextWindowPos(ImVec2(12.f, top + 12.f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(w, bottom - top - 24.f), ImGuiCond_Always);
    ImGui::Begin("Create", &app.showScenario,
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse);

    if (ImGui::BeginTabBar("mode")) {
        if (ImGui::BeginTabItem("Scenarios", nullptr, app.sandboxTabRequest == 0 ? ImGuiTabItemFlags_SetSelected : 0)) {
            app.sandbox = false;
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Sandbox", nullptr, app.sandboxTabRequest == 1 ? ImGuiTabItemFlags_SetSelected : 0)) {
            app.sandbox = true;
            ImGui::EndTabItem();
        }
        app.sandboxTabRequest = -1;
        ImGui::EndTabBar();
    }
    if (app.sandbox) {
        if (!app.editing) {
            ImGui::SeparatorText("Running scene");
            ImGui::PushTextWrapPos(0.f);
            ImGui::TextColored(kTextDim, "The scene is being simulated. Go back to the editor to change it "
                                         "and run it again.");
            ImGui::PopTextWrapPos();
            if (accentButton("Back to editor", ImVec2(-1, 40.f * app.uiScale))) {
                backToEditor(app);
            }
        } else {
            ImGui::BeginChild("sandbox", ImVec2(0, 0), ImGuiChildFlags_None);
            if (app.editor.panel(app.uiScale)) {
                startSceneRun(app);
            }
            ImGui::EndChild();
        }
        ImGui::End();
        return;
    }

    ImGui::SeparatorText("Choose a scenario");
    const auto& list = scenarios();
    const float listH = ImGui::GetContentRegionAvail().y - 210.f * app.uiScale;
    ImGui::BeginChild("scenarios", ImVec2(0, std::max(listH, 120.f)), ImGuiChildFlags_Borders);
    for (int i = 0; i < int(list.size()); ++i) {
        ImGui::PushID(i);
        const bool selected = app.scenario == i;
        const ImVec2 start = ImGui::GetCursorScreenPos();
        ImGui::BeginGroup();
        ImGui::PushFont(gFontBody);
        if (ImGui::Selectable(list[i].name, selected, ImGuiSelectableFlags_None)) {
            if (app.scenario != i) {
                app.scenario = i;
                app.particles = list[i].defaultParticles;
            }
        }
        ImGui::PopFont();
        if (selected) {
            ImGui::PushFont(gFontSmall);
            ImGui::PushStyleColor(ImGuiCol_Text, kTextDim);
            ImGui::PushTextWrapPos(ImGui::GetContentRegionAvail().x + ImGui::GetCursorPosX());
            ImGui::TextUnformatted(list[i].description);
            ImGui::PopTextWrapPos();
            ImGui::PopStyleColor();
            ImGui::PopFont();
        }
        ImGui::EndGroup();
        if (selected) {
            ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(start.x - 6.f, start.y),
                ImVec2(start.x - 3.f, ImGui::GetItemRectMax().y), ImGui::GetColorU32(kAccent), 2.f);
        }
        ImGui::Spacing();
        ImGui::PopID();
    }
    ImGui::EndChild();

    ImGui::SeparatorText("Setup");
    const Scenario& sc = list[app.scenario];
    ImGui::SetNextItemWidth(-1);
    ImGui::SliderInt("##particles", &app.particles, 500, sc.maxParticles, "%d particles",
        ImGuiSliderFlags_Logarithmic);
    ImGui::Checkbox("Override duration", &app.overrideDuration);
    if (app.overrideDuration) {
        ImGui::SetNextItemWidth(-1);
        ImGui::DragFloat("##duration", &app.duration, 1.f, 1.f, 1e9f, "%.0f s", ImGuiSliderFlags_Logarithmic);
    }
    ImGui::Spacing();
    if (accentButton("Launch simulation", ImVec2(-1, 40.f * app.uiScale))) {
        startRun(app);
    }
    ImGui::End();
}

void appearancePanel(App& app, float top, float bottom, float width) {
    const float w = 320.f * app.uiScale;
    ImGui::SetNextWindowPos(ImVec2(width - w - 12.f, top + 12.f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(w, bottom - top - 24.f), ImGuiCond_Always);
    ImGui::Begin("Appearance", &app.showAppearance,
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse);

    ImGui::SeparatorText("Style");
    int style = int(app.render.style);
    ImGui::RadioButton("Glow", &style, 0);
    ImGui::SameLine();
    ImGui::RadioButton("Solid spheres", &style, 1);
    app.render.style = Style(style);

    ImGui::SeparatorText("Colour");
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##field", fieldName(app.color.field))) {
        for (int f = 0; f < int(Field::Count); ++f) {
            const bool available = app.snap.count() == 0 || app.snap.hasField[f];
            if (!available) {
                ImGui::BeginDisabled();
            }
            if (ImGui::Selectable(fieldName(Field(f)), int(app.color.field) == f)) {
                app.color.field = Field(f);
                app.color.autoRange = true;
                app.needRecolor = true;
            }
            if (!available) {
                ImGui::EndDisabled();
            }
        }
        ImGui::EndCombo();
    }
    if (app.color.field != Field::Body) {
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##palette", palettes()[app.color.palette].name)) {
            for (int p = 0; p < int(palettes().size()); ++p) {
                ImGui::PushID(p);
                if (ImGui::Selectable("##pal", app.color.palette == p, 0,
                        ImVec2(0, ImGui::GetTextLineHeight() + 4.f))) {
                    app.color.palette = p;
                    app.needRecolor = true;
                }
                ImGui::SameLine(8.f);
                paletteStrip(palettes()[p], ImVec2(110.f * app.uiScale, ImGui::GetTextLineHeight()));
                ImGui::SameLine();
                ImGui::TextUnformatted(palettes()[p].name);
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        paletteStrip(palettes()[app.color.palette], ImVec2(ImGui::GetContentRegionAvail().x, 10.f));
        if (app.color.field != Field::Damage) {
            app.needRecolor |= ImGui::Checkbox("Logarithmic", &app.color.logScale);
            ImGui::SameLine();
        }
        app.needRecolor |= ImGui::Checkbox("Auto range", &app.color.autoRange);
        if (!app.color.autoRange) {
            ImGui::SetNextItemWidth(-1);
            app.needRecolor |= ImGui::DragFloat2("##range", app.color.range, 0.01f, 0.f, 0.f, "%.3g");
        }
    }

    ImGui::SeparatorText("Rendering");
    const float labelW = 92.f * app.uiScale;
    auto slider = [&](const char* label, float* v, float lo, float hi, const char* fmt, bool log) {
        ImGui::TextUnformatted(label);
        ImGui::SameLine(labelW);
        ImGui::SetNextItemWidth(-1);
        ImGui::PushID(label);
        ImGui::SliderFloat("##s", v, lo, hi, fmt, log ? ImGuiSliderFlags_Logarithmic : 0);
        ImGui::PopID();
    };
    slider("Size", &app.render.particleScale, 0.1f, 10.f, "%.2fx", true);
    slider("Brightness", &app.render.intensity, 0.05f, 8.f, "%.2f", true);
    slider("Exposure", &app.render.exposure, 0.1f, 8.f, "%.2f", true);
    slider("Bloom", &app.render.bloom, 0.f, 2.f, "%.2f", false);
    ImGui::Checkbox("Starfield", &app.render.stars);
    ImGui::SameLine();
    ImGui::ColorEdit3("Backdrop", app.render.background, ImGuiColorEditFlags_NoInputs);

    ImGui::SeparatorText("Camera");
    ImGui::Checkbox("Auto-frame", &app.autoFrame);
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Keep the particles in view. Panning or zooming turns this off.");
    }
    ImGui::Checkbox("Auto-orbit", &app.autoOrbit);
    {
        const int bodies = bodyCount(app.snap);
        char current[64];
        if (app.follow == Follow::Body) {
            std::snprintf(current, sizeof(current), "Body %d", app.followBody + 1);
        }
        ImGui::TextUnformatted("Follow");
        ImGui::SameLine(labelW);
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##follow", app.follow == Follow::None ? "Nothing"
                                          : app.follow == Follow::CentreOfMass ? "Centre of mass" : current)) {
            if (ImGui::Selectable("Nothing", app.follow == Follow::None)) {
                app.follow = Follow::None;
            }
            if (ImGui::Selectable("Centre of mass", app.follow == Follow::CentreOfMass)) {
                app.follow = Follow::CentreOfMass;
            }
            for (int b = 0; b < bodies; ++b) {
                ImGui::PushID(b);
                const Rgb col = categorical(b);
                ImGui::ColorButton("##c", ImVec4(col.r, col.g, col.b, 1), ImGuiColorEditFlags_NoTooltip,
                    ImVec2(ImGui::GetTextLineHeight(), ImGui::GetTextLineHeight()));
                ImGui::SameLine();
                char name[32];
                std::snprintf(name, sizeof(name), "Body %d", b + 1);
                if (ImGui::Selectable(name, app.follow == Follow::Body && app.followBody == b)) {
                    app.follow = Follow::Body;
                    app.followBody = b;
                    app.autoFrame = false;
                }
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Keep the camera centred on the whole system or on one body.");
        }
    }
    if (app.autoOrbit) {
        slider("Speed", &app.orbitSpeed, -1.f, 1.f, "%.2f", false);
    }
    if (ImGui::Button("Frame all", ImVec2(-1, 0))) {
        frameAll(app);
    }
    ImGui::End();
}

void transportBar(App& app, float y, float width, float height, float fps) {
    ImGui::SetNextWindowPos(ImVec2(0, y), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(width, height), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.f);
    ImGui::Begin("##transport", nullptr,
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopStyleVar();

    const RunState st = app.sim.state();
    const float bh = height - 2.f * ImGui::GetStyle().WindowPadding.y;
    const ImVec2 bs(bh * 1.6f, bh);
    if (st == RunState::Running) {
        if (ImGui::Button("Pause", bs)) {
            app.sim.pause(true);
        }
    } else if (st == RunState::Paused) {
        if (accentButton("Resume", bs)) {
            app.sim.pause(false);
        }
    } else {
        if (accentButton("Launch", bs)) {
            startRun(app);
        }
    }
    ImGui::SameLine();
    const bool active = st == RunState::Running || st == RunState::Paused || st == RunState::Preparing;
    ImGui::BeginDisabled(!active);
    if (ImGui::Button("Stop", bs)) {
        app.sim.stop();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(app.runningScenario == -1);
    if (ImGui::Button("Restart", bs)) {
        if (app.runningScenario == -2) {
            startSceneRun(app);
        } else {
            app.scenario = std::max(app.runningScenario, 0);
            app.sandbox = false;
            startRun(app);
        }
    }
    ImGui::EndDisabled();
    if (app.sandbox && !app.editing) {
        ImGui::SameLine();
        if (ImGui::Button("Editor", bs)) {
            backToEditor(app);
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Stop and go back to editing the scene");
        }
    }

    ImGui::SameLine(0.f, 24.f);
    ImGui::BeginGroup();
    const float progW = std::max(width * 0.32f, 200.f);
    const std::string stage = app.sim.stage();
    char overlay[160];
    std::snprintf(overlay, sizeof(overlay), "%s  %.0f%%", stage.empty() ? "No run" : stage.c_str(),
        100.0 * app.live.progress);
    ImGui::ProgressBar(float(app.live.progress), ImVec2(progW, bh * 0.45f), overlay);
    ImGui::PushFont(gFontSmall);
    ImGui::TextColored(kTextDim, "step %lld   dt %s s   wall %s", (long long)app.live.step,
        formatValue(app.live.timestep).c_str(), formatTime(app.sim.wallclock()).c_str());
    ImGui::PopFont();
    ImGui::EndGroup();

    ImGui::SameLine(0.f, 24.f);
    ImGui::BeginGroup();
    ImGui::PushFont(gFontSmall);
    ImGui::TextColored(kTextDim, "PARTICLES");
    ImGui::PopFont();
    ImGui::Text("%zu", app.snap.count());
    ImGui::EndGroup();
    ImGui::SameLine(0.f, 24.f);
    ImGui::BeginGroup();
    ImGui::PushFont(gFontSmall);
    ImGui::TextColored(kTextDim, "FRAME RATE");
    ImGui::PopFont();
    ImGui::Text("%.0f fps", fps);
    ImGui::EndGroup();
    if (st == RunState::Failed) {
        ImGui::SameLine(0.f, 24.f);
        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.45f, 1.f), "Error: %s", app.sim.error().c_str());
    }
    ImGui::End();
}

void showFrame(App& app, int index) {
    app.replay = index;
    app.snap = index >= 0 ? app.history.frames[index] : app.live;
    app.needRecolor = true;
}

/// Scrubber over the recorded frames of the run, like a video timeline.
void timeline(App& app, float left, float right, float bottom) {
    const int n = int(app.history.frames.size());
    if (n < 2) {
        return;
    }
    const float h = ImGui::GetFrameHeight() + 2.f * 10.f;
    ImGui::SetNextWindowPos(ImVec2(left + 12.f, bottom - h - 10.f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(right - left - 24.f, h), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.f, 10.f));
    ImGui::Begin("##timeline", nullptr,
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
            ImGuiWindowFlags_NoFocusOnAppearing);
    ImGui::PopStyleVar();
    const bool live = app.replay < 0;
    const float bw = 64.f * app.uiScale;
    if (ImGui::Button(app.replayPlaying ? "Pause##rp" : "Play##rp", ImVec2(bw, 0))) {
        if (live) {
            showFrame(app, 0);
        }
        app.replayPlaying = !app.replayPlaying;
        app.replayClock = 0.0;
    }
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Replay the recorded run");
    }
    ImGui::SameLine();
    int frame = live ? n - 1 : app.replay;
    const std::string label = formatTime(app.history.frames[frame].time);
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 2.f * bw - 2.f * ImGui::GetStyle().ItemSpacing.x);
    if (ImGui::SliderInt("##frame", &frame, 0, n - 1, label.c_str())) {
        showFrame(app, frame);
        app.replayPlaying = false;
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(bw);
    ImGui::DragFloat("##fps", &app.replayFps, 0.5f, 1.f, 240.f, "%.0f fps");
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Replay speed in recorded frames per second");
    }
    ImGui::SameLine();
    if (live) {
        ImGui::BeginDisabled();
    }
    if (accentButton("Live", ImVec2(bw, 0))) {
        app.replayPlaying = false;
        showFrame(app, -1);
    }
    if (live) {
        ImGui::EndDisabled();
    }
    ImGui::End();
}

void viewportOverlay(App& app, float left, float top, float right, float bottom) {
    if (app.sandbox && app.editing) {
        return;  // the editor draws its own overlay
    }
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    // simulated time, large, top-left of the viewport
    const float x = left + 24.f, y = top + 20.f;
    if (app.runningScenario >= 0 || app.runningScenario == -2) {
        std::string title = app.runningScenario >= 0 ? scenarios()[app.runningScenario].name : "Sandbox scene";
        if (app.replay >= 0) {
            title += "   (replay)";
        }
        dl->AddText(gFontSmall, gFontSmall->FontSize, ImVec2(x, y), ImGui::GetColorU32(kTextDim),
            title.c_str());
        const std::string t = "t = " + formatTime(app.snap.time);
        dl->AddText(gFontLarge, gFontLarge->FontSize, ImVec2(x, y + gFontSmall->FontSize + 4.f),
            ImGui::GetColorU32(kText), t.c_str());
    } else if (!app.sandbox) {
        const char* hint = "Pick a scenario and press Launch";
        const ImVec2 sz = gFontLarge->CalcTextSizeA(gFontLarge->FontSize, FLT_MAX, 0.f, hint);
        dl->AddText(gFontLarge, gFontLarge->FontSize,
            ImVec2((left + right - sz.x) * 0.5f, (top + bottom - sz.y) * 0.5f),
            ImGui::GetColorU32(ImVec4(1, 1, 1, 0.55f)), hint);
    }

    // colour legend, bottom-right of the viewport
    if (app.snap.count() > 0 && app.snap.hasField[int(app.color.field)]) {
        const float lw = 220.f * app.uiScale, lh = 10.f;
        const float lift = app.history.frames.size() >= 2 ? ImGui::GetFrameHeight() + 30.f : 0.f;
        const float lx = right - lw - 24.f, ly = bottom - 46.f - lift;
        const char* name = fieldName(app.color.field);
        dl->AddRectFilled(ImVec2(lx - 12.f, ly - gFontSmall->FontSize - 14.f),
            ImVec2(lx + lw + 12.f, ly + lh + gFontSmall->FontSize + 10.f),
            ImGui::GetColorU32(ImVec4(0.05f, 0.07f, 0.11f, 0.78f)), 8.f);
        dl->AddText(gFontSmall, gFontSmall->FontSize, ImVec2(lx, ly - gFontSmall->FontSize - 4.f),
            ImGui::GetColorU32(kText), name);
        if (app.color.field == Field::Body) {
            for (int i = 0; i < 4; ++i) {
                const Rgb c = categorical(i);
                const float bx = lx + float(i) * (lw / 4.f);
                dl->AddRectFilled(ImVec2(bx, ly), ImVec2(bx + lw / 4.f - 4.f, ly + lh),
                    ImGui::GetColorU32(ImVec4(c.r, c.g, c.b, 1)), 2.f);
            }
        } else {
            const Palette& pal = palettes()[app.color.palette];
            const int steps = 48;
            for (int i = 0; i < steps; ++i) {
                const Rgb a = pal.sample(float(i) / steps), b = pal.sample(float(i + 1) / steps);
                dl->AddRectFilledMultiColor(ImVec2(lx + lw * i / steps, ly), ImVec2(lx + lw * (i + 1) / steps, ly + lh),
                    ImGui::GetColorU32(ImVec4(a.r, a.g, a.b, 1)), ImGui::GetColorU32(ImVec4(b.r, b.g, b.b, 1)),
                    ImGui::GetColorU32(ImVec4(b.r, b.g, b.b, 1)), ImGui::GetColorU32(ImVec4(a.r, a.g, a.b, 1)));
            }
            const bool log = app.color.logScale && app.color.field != Field::Damage;
            auto label = [&](float v) { return formatValue(log ? std::pow(10.0, v) : v); };
            const std::string lo = label(app.color.range[0]), hi = label(app.color.range[1]);
            dl->AddText(gFontSmall, gFontSmall->FontSize, ImVec2(lx, ly + lh + 3.f), ImGui::GetColorU32(kTextDim),
                lo.c_str());
            const ImVec2 hs = gFontSmall->CalcTextSizeA(gFontSmall->FontSize, FLT_MAX, 0.f, hi.c_str());
            dl->AddText(gFontSmall, gFontSmall->FontSize, ImVec2(lx + lw - hs.x, ly + lh + 3.f),
                ImGui::GetColorU32(kTextDim), hi.c_str());
        }
    }
}

void helpWindows(App& app) {
    if (app.showHelp) {
        ImGui::OpenPopup("Controls");
        app.showHelp = false;
    }
    if (ImGui::BeginPopupModal("Controls", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        const char* rows[][2] = {
            { "Left drag", "Orbit the camera" },
            { "Right / middle drag", "Pan" },
            { "Scroll", "Zoom" },
            { "Enter", "Launch the scenario / run the sandbox scene" },
            { "Drag from palette", "Sandbox: place a new object" },
            { "Drag a body", "Sandbox: move it (Shift: up/down, Ctrl: snap)" },
            { "Drag yellow handle", "Sandbox: set velocity (Shift: vertical)" },
            { "Double-click a body", "Sandbox: focus the camera on it" },
            { "Del / Ctrl+D", "Sandbox: delete / duplicate the selection" },
            { "Space", "Pause / resume" },
            { "Esc", "Stop the run" },
            { "F", "Frame all particles" },
            { "A", "Toggle auto-frame" },
            { "O", "Toggle auto-orbit" },
            { "Tab", "Hide / show the interface" },
            { "Ctrl+Q", "Quit" },
        };
        if (ImGui::BeginTable("keys", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
            for (auto& r : rows) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextColored(kAccent, "%s", r[0]);
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(r[1]);
            }
            ImGui::EndTable();
        }
        if (ImGui::Button("Close", ImVec2(-1, 0))) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (app.showAbout) {
        ImGui::OpenPopup("About OpenSPH Studio");
        app.showAbout = false;
    }
    if (ImGui::BeginPopupModal("About OpenSPH Studio", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::PushFont(gFontLarge);
        ImGui::TextColored(kAccent, "OpenSPH Studio");
        ImGui::PopFont();
        ImGui::Text("Version %s", STUDIO_VERSION);
        ImGui::Spacing();
        ImGui::TextUnformatted("A native Linux interface for the OpenSPH simulation engine.");
        ImGui::TextUnformatted("Physics: OpenSPH by Pavel Sevecek (MIT licence).");
        ImGui::TextUnformatted("Interface: Dear ImGui by Omar Cornut (MIT licence).");
        ImGui::Spacing();
        if (ImGui::Button("Close", ImVec2(-1, 0))) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

// ------------------------------------------------------------------ input

struct Mouse {
    double lastX = 0, lastY = 0;
    bool init = false;
};

void handleInput(App& app, Mouse& mouse, float dt) {
    ImGuiIO& io = ImGui::GetIO();
    double mx, my;
    glfwGetCursorPos(app.window, &mx, &my);
    const float dx = mouse.init ? float(mx - mouse.lastX) : 0.f;
    const float dy = mouse.init ? float(my - mouse.lastY) : 0.f;
    mouse.lastX = mx, mouse.lastY = my, mouse.init = true;

    if (!io.WantCaptureMouse) {
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left) && !app.editorMouse) {
            app.camera.yaw -= dx * 0.006f;
            app.camera.pitch = std::min(std::max(app.camera.pitch + dy * 0.006f, -1.55f), 1.55f);
        }
        if (ImGui::IsMouseDown(ImGuiMouseButton_Right) || ImGui::IsMouseDown(ImGuiMouseButton_Middle)) {
            // pan in the camera plane
            float e[3];
            app.camera.eye(e);
            float f[3] = { app.camera.target[0] - e[0], app.camera.target[1] - e[1], app.camera.target[2] - e[2] };
            const float fl = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
            for (float& c : f) {
                c /= fl;
            }
            float r[3] = { f[1], -f[0], 0.f };
            const float rl = std::sqrt(r[0] * r[0] + r[1] * r[1]) + 1e-9f;
            r[0] /= rl, r[1] /= rl;
            const float u[3] = { r[1] * f[2] - r[2] * f[1], r[2] * f[0] - r[0] * f[2], r[0] * f[1] - r[1] * f[0] };
            const float k = app.camera.distance * 0.0015f;
            for (int i = 0; i < 3; ++i) {
                app.camera.target[i] += (-dx * r[i] + dy * u[i]) * k;
            }
            app.follow = Follow::None;
            app.autoFrame = false;
        }
        if (io.MouseWheel != 0.f) {
            app.camera.distance *= std::pow(0.88f, io.MouseWheel);
            app.autoFrame = false;
        }
    }
    if (!io.WantCaptureKeyboard) {
        if (ImGui::IsKeyPressed(ImGuiKey_Tab, false)) {
            app.showUi = !app.showUi;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Space, false)) {
            const RunState st = app.sim.state();
            if (st == RunState::Running || st == RunState::Paused) {
                app.sim.pause(st == RunState::Running);
            }
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false)) {
            startRun(app);
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            app.sim.stop();
        }
        if (ImGui::IsKeyPressed(ImGuiKey_F, false)) {
            if (app.sandbox && app.editing) {
                app.editor.frame(app.camera);
            } else {
                frameAll(app);
            }
        }
        if (ImGui::IsKeyPressed(ImGuiKey_A, false)) {
            app.autoFrame = !app.autoFrame;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_O, false)) {
            app.autoOrbit = !app.autoOrbit;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_H, false)) {
            app.showHelp = true;
        }
        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Q, false)) {
            glfwSetWindowShouldClose(app.window, 1);
        }
    }
    if (app.autoOrbit) {
        app.camera.yaw += app.orbitSpeed * dt;
    }
}

bool writePpm(const char* path, int w, int h) {
    std::vector<unsigned char> px(std::size_t(w) * h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadBuffer(GL_BACK);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    FILE* f = std::fopen(path, "wb");
    if (!f) {
        return false;
    }
    std::fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int y = h - 1; y >= 0; --y) {
        std::fwrite(px.data() + std::size_t(y) * w * 3, 1, std::size_t(w) * 3, f);
    }
    std::fclose(f);
    return true;
}

} // namespace

int main(int argc, char** argv) {
    App app;
    if (!parseOptions(argc, argv, app.opt)) {
        return 0;
    }
    app.scenario = app.opt.scenario;
    app.particles = app.opt.particles > 0 ? app.opt.particles : scenarios()[app.scenario].defaultParticles;
    if (app.opt.style >= 0) {
        app.render.style = Style(app.opt.style);
        app.styleForced = true;
    }

    if (!glfwInit()) {
        std::fprintf(stderr, "Failed to initialise GLFW (is a display available?)\n");
        return 1;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_SAMPLES, 0);
    app.window = glfwCreateWindow(app.opt.width, app.opt.height, "OpenSPH Studio", nullptr, nullptr);
    if (!app.window) {
        std::fprintf(stderr, "Failed to create an OpenGL 3.3 window\n");
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(app.window);
    glfwSwapInterval(1);
    glewExperimental = GL_TRUE;
    if (glewInit() != GLEW_OK) {
        std::fprintf(stderr, "Failed to initialise GLEW\n");
        return 1;
    }
    glGetError();  // GLEW may leave a benign error behind on core profiles

    float xs = 1.f, ys = 1.f;
    glfwGetWindowContentScale(app.window, &xs, &ys);
    app.uiScale = std::max(1.f, std::max(xs, ys));

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    loadFonts(app.uiScale);
    applyTheme(app.uiScale);
    ImGui_ImplGlfw_InitForOpenGL(app.window, true);
    ImGui_ImplOpenGL3_Init("#version 330 core");

    if (!app.renderer.init()) {
        std::fprintf(stderr, "Failed to initialise the renderer\n");
        return 1;
    }
    if (app.opt.sandbox) {
        app.sandbox = true;
        app.sandboxTabRequest = 1;
        if (app.opt.scenePath) {
            Scene s;
            std::string err;
            if (!loadScene(s, app.opt.scenePath, err)) {
                std::fprintf(stderr, "%s\n", err.c_str());
                return 1;
            }
            app.editor.load(s);
        } else if (app.opt.example >= 0) {
            app.editor.load(makeExample(std::min(app.opt.example, exampleCount() - 1)));
        }
        app.editor.frame(app.camera);
        app.camera.pitch = 0.6f;
    }
    if (app.opt.autostart) {
        startRun(app);
    }

    Mouse mouse;
    double last = glfwGetTime();
    const double launchTime = last;
    float fps = 0.f;
    while (!glfwWindowShouldClose(app.window)) {
        glfwPollEvents();
        const double now = glfwGetTime();
        const float dt = float(now - last);
        last = now;
        fps = fps == 0.f ? 1.f / std::max(dt, 1e-3f) : fps * 0.95f + 0.05f / std::max(dt, 1e-3f);

        // pick up new simulation data
        bool fresh = false;
        if (app.sim.fetch(app.live, app.snapVersion)) {
            app.history.add(app.live);
            if (app.replay < 0) {
                app.snap = app.live;
                fresh = true;
            }
        }
        if (app.replayPlaying && app.replay >= 0) {
            app.replayClock += double(dt) * app.replayFps;
            int next = app.replay;
            while (app.replayClock >= 1.0) {
                app.replayClock -= 1.0;
                ++next;
            }
            if (next >= int(app.history.frames.size())) {
                next = int(app.history.frames.size()) - 1;
                app.replayPlaying = false;
            }
            if (next != app.replay) {
                showFrame(app, next);
                fresh = true;
            }
        }
        if (fresh) {
            app.needRecolor = true;
            // multi-stage scenarios can move or rescale the particles between stages
            if (app.sim.stageIndex() != app.lastStage) {
                app.lastStage = app.sim.stageIndex();
                app.frameOnNext = true;
            }
            if (app.frameOnNext && app.snap.count() > 0) {
                frameAll(app);
                app.frameOnNext = false;
            }
            if (app.autoFrame && !app.frameOnNext) {
                app.goal.valid = computeFraming(app, app.goal.target, app.goal.distance);
            }
            if (app.follow == Follow::CentreOfMass && app.snap.count() > 0) {
                centerOfMass(app.snap, app.camera.target);
                app.goal.valid = false;
            } else if (app.follow == Follow::Body) {
                if (bodyCentre(app.snap, app.followBody, app.camera.target)) {
                    app.goal.valid = false;
                }
            }
        }
        if (app.autoFrame && app.goal.valid) {
            const float k = 1.f - std::exp(-dt * 2.5f);
            for (int i = 0; i < 3; ++i) {
                app.camera.target[i] += (app.goal.target[i] - app.camera.target[i]) * k;
            }
            app.camera.distance *= std::pow(app.goal.distance / app.camera.distance, k);
        }
        const bool editorVisible = app.sandbox && app.editing;
        if (editorVisible != !app.particlesShown) {
            app.particlesShown = !editorVisible;
            if (editorVisible) {
                app.renderer.upload({}, {});
                app.editor.frame(app.camera);
                app.autoFrame = false;
                app.goal.valid = false;
            } else {
                app.needRecolor = true;
            }
        }
        if (app.needRecolor && app.particlesShown) {
            recolor(app);
            app.renderer.upload(app.snap.pos, app.rgb);
            app.needRecolor = false;
        }

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        int fw, fh, ww, wh;
        glfwGetFramebufferSize(app.window, &fw, &fh);
        glfwGetWindowSize(app.window, &ww, &wh);
        const float menuH = ImGui::GetFrameHeight();
        const float barH = 64.f * app.uiScale;
        if (app.showUi) {
            menuBar(app);
            const float bottom = float(wh) - barH;
            if (app.showScenario) {
                scenarioPanel(app, menuH, bottom);
            }
            if (app.showAppearance) {
                appearancePanel(app, menuH, bottom, float(ww));
            }
            transportBar(app, bottom, float(ww), barH, fps);
            const float left = app.showScenario ? 352.f * app.uiScale + 12.f : 0.f;
            const float right = app.showAppearance ? float(ww) - 332.f * app.uiScale - 12.f : float(ww);
            if (!(app.sandbox && app.editing)) {
                timeline(app, left, right, bottom);
            }
            viewportOverlay(app, left, menuH, right, bottom);
            app.editorMouse = false;
            if (app.sandbox && app.editing) {
                ViewRect view;
                view.width = float(ww), view.height = float(wh);
                view.left = left, view.right = right, view.top = menuH, view.bottom = bottom;
                app.editorMouse = app.editor.viewport(app.camera, view, app.uiScale);
                app.editor.shortcuts();
            }
        }
        handleInput(app, mouse, dt);
        helpWindows(app);
        ImGui::Render();

        app.renderer.render(app.camera, fw, fh, app.render);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        if (app.opt.snapshotPath && now - launchTime >= app.opt.snapshotAfter) {
            const bool ok = writePpm(app.opt.snapshotPath, fw, fh);
            std::printf("screenshot %s: %s (%zu particles, t=%s, step %lld, %s)\n", app.opt.snapshotPath,
                ok ? "written" : "FAILED", app.snap.count(), formatTime(app.snap.time).c_str(),
                (long long)app.snap.step, stateName(app.sim.state()));
            glfwSetWindowShouldClose(app.window, 1);
        }
        glfwSwapBuffers(app.window);
    }

    app.sim.stop();
    app.renderer.shutdown();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(app.window);
    glfwTerminate();
    return 0;
}

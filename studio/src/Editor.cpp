#include "Editor.h"

#include "Ui.h"

#include "imgui.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace Studio {

namespace {

// ------------------------------------------------------------------ camera geometry

/// Camera basis in double precision, for projecting scene points to the screen and back.
struct Projector {
    double e[3], f[3], s[3], u[3];
    double tanHalf, aspect, near;
    float w, h;

    Projector(const Camera& cam, float width, float height)
        : w(width)
        , h(height) {
        float ef[3];
        cam.eye(ef);
        for (int k = 0; k < 3; ++k) {
            e[k] = ef[k];
            f[k] = cam.target[k] - ef[k];
        }
        normalize(f);
        // s = f x up(z)
        s[0] = f[1], s[1] = -f[0], s[2] = 0.0;
        if (std::hypot(s[0], s[1]) < 1e-9) {
            s[0] = 1.0, s[1] = 0.0;
        }
        normalize(s);
        u[0] = s[1] * f[2] - s[2] * f[1];
        u[1] = s[2] * f[0] - s[0] * f[2];
        u[2] = s[0] * f[1] - s[1] * f[0];
        tanHalf = std::tan(cam.fovy * 0.5);
        aspect = width / std::max(height, 1.f);
        near = cam.distance * 0.001;
    }

    static void normalize(double v[3]) {
        const double l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        if (l > 0) {
            v[0] /= l, v[1] /= l, v[2] /= l;
        }
    }

    /// Camera-space coordinates (x right, y up, z forward).
    void toCamera(const double p[3], double c[3]) const {
        const double d[3] = { p[0] - e[0], p[1] - e[1], p[2] - e[2] };
        c[0] = d[0] * s[0] + d[1] * s[1] + d[2] * s[2];
        c[1] = d[0] * u[0] + d[1] * u[1] + d[2] * u[2];
        c[2] = d[0] * f[0] + d[1] * f[1] + d[2] * f[2];
    }

    ImVec2 cameraToScreen(const double c[3]) const {
        return ImVec2(float((c[0] / (c[2] * tanHalf * aspect) + 1.0) * 0.5 * w),
            float((1.0 - c[1] / (c[2] * tanHalf)) * 0.5 * h));
    }

    bool project(const double p[3], ImVec2& out, double* depth = nullptr) const {
        double c[3];
        toCamera(p, c);
        if (depth) {
            *depth = c[2];
        }
        if (c[2] <= near) {
            return false;
        }
        out = cameraToScreen(c);
        return true;
    }

    /// Pixels per metre at a given depth.
    double scaleAt(double depth) const {
        return 0.5 * h / (std::max(depth, near) * tanHalf);
    }

    void ray(float mx, float my, double dir[3]) const {
        const double nx = (2.0 * mx / w - 1.0) * tanHalf * aspect;
        const double ny = (1.0 - 2.0 * my / h) * tanHalf;
        for (int k = 0; k < 3; ++k) {
            dir[k] = f[k] + s[k] * nx + u[k] * ny;
        }
        normalize(dir);
    }

    /// Intersects the mouse ray with the horizontal plane z = planeZ.
    bool hitPlane(float mx, float my, double planeZ, double out[3]) const {
        double d[3];
        ray(mx, my, d);
        if (std::fabs(d[2]) < 1e-6) {
            return false;
        }
        const double t = (planeZ - e[2]) / d[2];
        if (t <= 0) {
            return false;
        }
        for (int k = 0; k < 3; ++k) {
            out[k] = e[k] + d[k] * t;
        }
        return true;
    }

    /// Mouse point on the plane through `through` facing the camera (fallback for edge-on views).
    void hitFacing(float mx, float my, const double through[3], double out[3]) const {
        double d[3];
        ray(mx, my, d);
        const double num = (through[0] - e[0]) * f[0] + (through[1] - e[1]) * f[1] + (through[2] - e[2]) * f[2];
        const double den = d[0] * f[0] + d[1] * f[1] + d[2] * f[2];
        const double t = num / std::max(den, 1e-9);
        for (int k = 0; k < 3; ++k) {
            out[k] = e[k] + d[k] * t;
        }
    }

    /// Projects a 3D segment, clipping it at the near plane.
    bool segment(const double a[3], const double b[3], ImVec2& pa, ImVec2& pb) const {
        double ca[3], cb[3];
        toCamera(a, ca);
        toCamera(b, cb);
        const double n = near * 2.0;
        if (ca[2] <= n && cb[2] <= n) {
            return false;
        }
        if (ca[2] <= n || cb[2] <= n) {
            double* behind = ca[2] <= n ? ca : cb;
            const double* front = ca[2] <= n ? cb : ca;
            const double t = (n - behind[2]) / (front[2] - behind[2]);
            for (int k = 0; k < 3; ++k) {
                behind[k] = behind[k] + (front[k] - behind[k]) * t;
            }
        }
        pa = cameraToScreen(ca);
        pb = cameraToScreen(cb);
        return true;
    }
};

ImU32 rgba(const float c[3], float a, float mult = 1.f) {
    return ImGui::GetColorU32(ImVec4(std::min(c[0] * mult, 1.f), std::min(c[1] * mult, 1.f),
        std::min(c[2] * mult, 1.f), a));
}

/// A lit sphere drawn with concentric discs shifted towards the light.
void drawSphere(ImDrawList* dl, ImVec2 c, float r, const float col[3], float alpha) {
    const int steps = r > 6.f ? 12 : 3;
    dl->AddCircleFilled(c, r, rgba(col, alpha, 0.22f), 48);
    for (int i = 1; i <= steps; ++i) {
        const float t = float(i) / float(steps);
        const float rr = r * (1.f - 0.82f * t);
        const ImVec2 cc(c.x - 0.38f * r * t, c.y - 0.38f * r * t);
        dl->AddCircleFilled(cc, rr, rgba(col, alpha * 0.55f, 0.35f + 0.9f * t), 40);
    }
    // soft rim light
    dl->AddCircle(c, r, rgba(col, 0.35f * alpha, 1.4f), 48, std::max(1.f, r * 0.04f));
}

void drawLabel(ImDrawList* dl, ImVec2 p, const char* text, ImU32 col) {
    ImFont* font = gFontSmall ? gFontSmall : ImGui::GetFont();
    const float size = font->FontSize;
    const ImVec2 ts = font->CalcTextSizeA(size, FLT_MAX, 0.f, text);
    dl->AddRectFilled(ImVec2(p.x - 4, p.y - 2), ImVec2(p.x + ts.x + 4, p.y + ts.y + 2),
        ImGui::GetColorU32(ImVec4(0.03f, 0.05f, 0.09f, 0.72f)), 4.f);
    dl->AddText(font, size, p, col, text);
}

float dist2(ImVec2 a, ImVec2 b) {
    return (a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y);
}

/// Seconds of motion represented by the velocity arrow, so 1 km/s is ~4% of the view distance.
double arrowSeconds(const Camera& cam) {
    return cam.distance * 0.04 / 1000.0;
}

double niceStep(double x) {
    return std::pow(10.0, std::floor(std::log10(std::max(x, 1e-9))));
}

} // namespace

// ------------------------------------------------------------------ editor

Editor::Editor() {
    scene = makeExample(0);
    selected = scene.bodies.empty() ? -1 : scene.bodies.back().id;
    const char* home = std::getenv("HOME");
    std::snprintf(path_, sizeof(path_), "%s/opensph-scene.txt", home ? home : ".");
}

void Editor::load(const Scene& s) {
    scene = s;
    selected = scene.bodies.empty() ? -1 : scene.bodies.front().id;
    drag_ = Drag::None;
    predictedHash_ = 0;
}

std::uint64_t Editor::sceneHash() const {
    // FNV-1a over everything that affects the prediction
    std::uint64_t h = 1469598103934665603ull;
    auto mix = [&h](const void* p, std::size_t n) {
        const unsigned char* c = static_cast<const unsigned char*>(p);
        for (std::size_t i = 0; i < n; ++i) {
            h = (h ^ c[i]) * 1099511628211ull;
        }
    };
    for (const Body& b : scene.bodies) {
        mix(&b.id, sizeof(b.id));
        mix(&b.kind, sizeof(b.kind));
        mix(&b.radius, sizeof(b.radius));
        mix(b.pos, sizeof(b.pos));
        mix(b.vel, sizeof(b.vel));
    }
    mix(&scene.duration, sizeof(scene.duration));
    const std::size_t n = scene.bodies.size();
    mix(&n, sizeof(n));
    return h;
}

const Prediction& Editor::prediction() {
    const std::uint64_t h = sceneHash();
    if (h != predictedHash_) {
        prediction_ = predict(scene);
        predictedHash_ = h;
    }
    return prediction_;
}

void Editor::frame(Camera& cam) const {
    if (scene.bodies.empty()) {
        cam.target[0] = cam.target[1] = cam.target[2] = 0.f;
        cam.distance = 1.5e6f;
        return;
    }
    double lo[3] = { 1e300, 1e300, 1e300 }, hi[3] = { -1e300, -1e300, -1e300 };
    for (const Body& b : scene.bodies) {
        for (int k = 0; k < 3; ++k) {
            lo[k] = std::min(lo[k], b.pos[k] - b.radius);
            hi[k] = std::max(hi[k], b.pos[k] + b.radius);
        }
    }
    double ext = 0.0;
    for (int k = 0; k < 3; ++k) {
        cam.target[k] = float(0.5 * (lo[k] + hi[k]));
        ext = std::max(ext, hi[k] - lo[k]);
    }
    cam.distance = float(ext * 0.5 / std::tan(cam.fovy * 0.5) * 1.5);
}

void Editor::addBody(BodyKind kind, const double pos[3]) {
    Body& b = scene.add(kind, pos);
    selected = b.id;
}

void Editor::duplicateSelected() {
    Body* b = scene.find(selected);
    if (!b) {
        return;
    }
    Body copy = *b;
    copy.id = scene.nextId++;
    copy.pos[1] += 3.0 * copy.radius;
    copy.name += " copy";
    scene.bodies.push_back(copy);
    selected = copy.id;
}

void Editor::deleteSelected() {
    scene.remove(selected);
    selected = -1;
}

void Editor::shortcuts() {
    ImGuiIO& io = ImGui::GetIO();
    if (io.WantCaptureKeyboard) {
        return;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Delete, false) || ImGui::IsKeyPressed(ImGuiKey_Backspace, false)) {
        deleteSelected();
    }
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_D, false)) {
        duplicateSelected();
    }
}

// ------------------------------------------------------------------ viewport

bool Editor::viewport(Camera& cam, const ViewRect& view, float uiScale) {
    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const Projector pj(cam, view.width, view.height);
    const ImVec2 mouse = io.MousePos;
    for (int k = 0; k < 3; ++k) {
        lastTarget_[k] = cam.target[k];
    }
    const bool mouseInView =
        mouse.x >= view.left && mouse.x <= view.right && mouse.y >= view.top && mouse.y <= view.bottom;

    // ---- reference grid on the z = 0 plane
    const double step = niceStep(cam.distance * 0.25);
    const int lines = 20;
    const double cx = std::round(cam.target[0] / step) * step, cy = std::round(cam.target[1] / step) * step;
    for (int i = -lines; i <= lines; ++i) {
        const bool major = (long long)std::llround((cx + i * step) / step) % 10 == 0;
        const bool majorY = (long long)std::llround((cy + i * step) / step) % 10 == 0;
        const float fade = 1.f - float(std::abs(i)) / float(lines + 1);
        ImVec2 a, b;
        const double x = cx + i * step;
        double p0[3] = { x, cy - lines * step, 0 }, p1[3] = { x, cy + lines * step, 0 };
        if (pj.segment(p0, p1, a, b)) {
            dl->AddLine(a, b, ImGui::GetColorU32(ImVec4(0.35f, 0.55f, 0.75f, (major ? 0.30f : 0.12f) * fade)));
        }
        const double y = cy + i * step;
        double q0[3] = { cx - lines * step, y, 0 }, q1[3] = { cx + lines * step, y, 0 };
        if (pj.segment(q0, q1, a, b)) {
            dl->AddLine(a, b, ImGui::GetColorU32(ImVec4(0.35f, 0.55f, 0.75f, (majorY ? 0.30f : 0.12f) * fade)));
        }
    }

    const Prediction& pred = prediction();

    // ---- predicted trajectories
    for (std::size_t i = 0; i < scene.bodies.size() && i < pred.paths.size(); ++i) {
        const std::vector<float>& path = pred.paths[i];
        const float* col = kindInfo(scene.bodies[i].kind).color;
        const bool sel = scene.bodies[i].id == selected;
        for (std::size_t j = 3; j + 2 < path.size(); j += 3) {
            const double a[3] = { path[j - 3], path[j - 2], path[j - 1] };
            const double b[3] = { path[j], path[j + 1], path[j + 2] };
            ImVec2 pa, pb;
            if (pj.segment(a, b, pa, pb)) {
                const float t = float(j) / float(path.size());
                dl->AddLine(pa, pb, rgba(col, (sel ? 0.85f : 0.5f) * (1.f - 0.6f * t), 1.1f), sel ? 2.f : 1.3f);
            }
        }
    }

    // ---- bodies, far to near
    struct Item {
        int index;
        double depth;
        ImVec2 screen;
        float radius;
        bool visible;
    };
    std::vector<Item> items;
    for (int i = 0; i < int(scene.bodies.size()); ++i) {
        const Body& b = scene.bodies[i];
        Item it{ i, 0, ImVec2(), 0.f, false };
        it.visible = pj.project(b.pos, it.screen, &it.depth);
        it.radius = it.visible ? std::max(float(b.radius * pj.scaleAt(it.depth)), 4.f) : 0.f;
        items.push_back(it);
    }
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.depth > b.depth; });

    for (const Item& it : items) {
        const Body& b = scene.bodies[it.index];
        const float* col = kindInfo(b.kind).color;
        // drop line to the reference plane and its footprint
        const double foot[3] = { b.pos[0], b.pos[1], 0.0 };
        ImVec2 pa, pb;
        if (std::fabs(b.pos[2]) > b.radius && pj.segment(b.pos, foot, pa, pb)) {
            dl->AddLine(pa, pb, rgba(col, 0.35f), 1.f);
            dl->AddCircle(pb, 4.f, rgba(col, 0.5f), 16, 1.f);
        }
        if (!it.visible) {
            continue;
        }
        drawSphere(dl, it.screen, it.radius, col, 1.f);
        const bool sel = b.id == selected;
        if (sel) {
            dl->AddCircle(it.screen, it.radius + 4.f, ImGui::GetColorU32(kAccent), 64, 2.f);
        }
        drawLabel(dl, ImVec2(it.screen.x + it.radius * 0.75f + 8.f, it.screen.y - it.radius * 0.75f - 10.f),
            b.name.c_str(), ImGui::GetColorU32(sel ? kText : kTextDim));
    }

    // ---- velocity arrows (all bodies) and the handle of the selected one
    const double k = arrowSeconds(cam);
    ImVec2 handle(-1e9f, -1e9f);
    bool handleValid = false;
    for (const Body& b : scene.bodies) {
        const double speed = std::sqrt(b.vel[0] * b.vel[0] + b.vel[1] * b.vel[1] + b.vel[2] * b.vel[2]);
        const bool sel = b.id == selected;
        ImVec2 ps;
        double depth;
        if (!pj.project(b.pos, ps, &depth)) {
            continue;
        }
        ImVec2 tipScreen;
        bool tipOk = false;
        if (speed > 0.0) {
            const double tip[3] = { b.pos[0] + b.vel[0] * k, b.pos[1] + b.vel[1] * k, b.pos[2] + b.vel[2] * k };
            ImVec2 pa, pb;
            if (pj.segment(b.pos, tip, pa, pb)) {
                const ImU32 c = sel ? ImGui::GetColorU32(ImVec4(1.0f, 0.82f, 0.35f, 1.f))
                                    : ImGui::GetColorU32(ImVec4(1.0f, 0.82f, 0.35f, 0.55f));
                dl->AddLine(pa, pb, c, sel ? 2.5f : 1.5f);
                // arrow head
                const float dx = pb.x - pa.x, dy = pb.y - pa.y, l = std::sqrt(dx * dx + dy * dy);
                if (l > 8.f) {
                    const float ux = dx / l, uy = dy / l, hs = 10.f;
                    dl->AddTriangleFilled(pb, ImVec2(pb.x - ux * hs - uy * hs * 0.5f, pb.y - uy * hs + ux * hs * 0.5f),
                        ImVec2(pb.x - ux * hs + uy * hs * 0.5f, pb.y - uy * hs - ux * hs * 0.5f), c);
                }
                tipScreen = pb;
                tipOk = true;
            }
        }
        if (sel) {
            if (!tipOk) {
                const float r = std::max(float(b.radius * pj.scaleAt(depth)), 4.f);
                tipScreen = ImVec2(ps.x + r + 26.f, ps.y);
            }
            handle = tipScreen;
            handleValid = true;
            const float hs = 7.f;
            const bool hot = drag_ == Drag::Velocity || dist2(mouse, handle) < 12.f * 12.f;
            dl->AddQuadFilled(ImVec2(handle.x, handle.y - hs), ImVec2(handle.x + hs, handle.y),
                ImVec2(handle.x, handle.y + hs), ImVec2(handle.x - hs, handle.y),
                ImGui::GetColorU32(hot ? ImVec4(1.f, 0.95f, 0.7f, 1.f) : ImVec4(1.0f, 0.82f, 0.35f, 1.f)));
            char buf[64];
            std::snprintf(buf, sizeof(buf), "%s", formatSpeed(speed).c_str());
            if (speed > 0 || hot) {
                drawLabel(dl, ImVec2(handle.x + 10.f, handle.y - 22.f), speed > 0 ? buf : "drag to set velocity",
                    ImGui::GetColorU32(ImVec4(1.0f, 0.86f, 0.5f, 1.f)));
            }
        }
    }

    // ---- impacts
    for (const Impact& im : pred.impacts) {
        ImVec2 p;
        if (!pj.project(im.pos, p)) {
            continue;
        }
        const ImU32 c = ImGui::GetColorU32(kWarn);
        dl->AddCircle(p, 9.f, c, 24, 2.f);
        dl->AddLine(ImVec2(p.x - 13, p.y - 13), ImVec2(p.x - 6, p.y - 6), c, 2.f);
        dl->AddLine(ImVec2(p.x + 13, p.y + 13), ImVec2(p.x + 6, p.y + 6), c, 2.f);
        dl->AddLine(ImVec2(p.x - 13, p.y + 13), ImVec2(p.x - 6, p.y + 6), c, 2.f);
        dl->AddLine(ImVec2(p.x + 13, p.y - 13), ImVec2(p.x + 6, p.y - 6), c, 2.f);
        char buf[160];
        std::snprintf(buf, sizeof(buf), "Impact in %s  |  %s  |  %.0f deg", formatTime(im.time).c_str(),
            formatSpeed(im.speed).c_str(), im.angle);
        drawLabel(dl, ImVec2(p.x + 16.f, p.y + 10.f), buf, c);
    }

    // ---- hint line
    {
        const char* hint = scene.bodies.empty()
                               ? "Drag an object from the Add objects palette into the view"
                               : "Drag a body to move it  |  Shift+drag: height  |  drag the yellow handle: velocity  "
                                 "|  Ctrl: snap  |  Del: delete  |  Ctrl+D: duplicate  |  double-click: focus";
        ImFont* font = gFontSmall ? gFontSmall : ImGui::GetFont();
        const ImVec2 ts = font->CalcTextSizeA(font->FontSize, FLT_MAX, 0.f, hint);
        const ImVec2 p((view.left + view.right - ts.x) * 0.5f, view.bottom - ts.y - 18.f * uiScale);
        drawLabel(dl, p, hint, ImGui::GetColorU32(kTextDim));
    }

    // ---- dropping a new body from the palette
    if (paletteDrag_ >= 0) {
        const BodyKind kind = BodyKind(paletteDrag_);
        double at[3];
        const bool onPlane = pj.hitPlane(mouse.x, mouse.y, 0.0, at);
        if (!onPlane) {
            const double t[3] = { cam.target[0], cam.target[1], cam.target[2] };
            pj.hitFacing(mouse.x, mouse.y, t, at);
        }
        if (mouseInView) {
            ImVec2 p;
            double depth;
            if (pj.project(at, p, &depth)) {
                const float r = std::max(float(kindInfo(kind).defaultRadius * pj.scaleAt(depth)), 6.f);
                drawSphere(dl, p, r, kindInfo(kind).color, 0.6f);
                drawLabel(dl, ImVec2(p.x + r + 8.f, p.y - 8.f), "Release to place", ImGui::GetColorU32(kText));
            }
        }
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            if (mouseInView) {
                addBody(kind, at);
            }
            paletteDrag_ = -1;
        }
        return true;
    }

    // ---- mouse editing
    if (drag_ != Drag::None) {
        Body* b = scene.find(selected);
        if (!b || !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            drag_ = Drag::None;
            return b != nullptr;
        }
        const bool shift = io.KeyShift;
        if (drag_ == Drag::Move) {
            if (shift) {
                double depth;
                ImVec2 p;
                pj.project(b->pos, p, &depth);
                b->pos[2] -= io.MouseDelta.y / pj.scaleAt(depth);
                planeZ_ = b->pos[2];
                shiftDrag_ = true;
            } else {
                double hit[3];
                if (shiftDrag_) {
                    // re-anchor after a vertical move so the body does not jump
                    shiftDrag_ = false;
                    if (pj.hitPlane(mouse.x, mouse.y, planeZ_, hit)) {
                        grabOffset_[0] = hit[0] - b->pos[0];
                        grabOffset_[1] = hit[1] - b->pos[1];
                    }
                } else if (pj.hitPlane(mouse.x, mouse.y, planeZ_, hit)) {
                    b->pos[0] = hit[0] - grabOffset_[0];
                    b->pos[1] = hit[1] - grabOffset_[1];
                    if (io.KeyCtrl) {
                        const double snap = niceStep(cam.distance * 0.25) * 0.5;
                        b->pos[0] = std::round(b->pos[0] / snap) * snap;
                        b->pos[1] = std::round(b->pos[1] / snap) * snap;
                    }
                }
            }
        } else if (drag_ == Drag::Velocity) {
            if (shift) {
                double depth;
                ImVec2 p;
                pj.project(b->pos, p, &depth);
                b->vel[2] -= io.MouseDelta.y / pj.scaleAt(depth) / k;
                shiftDrag_ = true;
            } else {
                const double tipZ = b->pos[2] + b->vel[2] * k;
                double hit[3];
                bool ok = pj.hitPlane(mouse.x, mouse.y, tipZ, hit);
                if (!ok) {
                    pj.hitFacing(mouse.x, mouse.y, b->pos, hit);
                    ok = true;
                }
                if (ok) {
                    b->vel[0] = (hit[0] - b->pos[0]) / k;
                    b->vel[1] = (hit[1] - b->pos[1]) / k;
                    if (io.KeyCtrl) {
                        // snap speed to 0.5 km/s steps, keeping direction
                        const double sp = std::sqrt(b->vel[0] * b->vel[0] + b->vel[1] * b->vel[1]);
                        if (sp > 0) {
                            const double snapped = std::max(500.0, std::round(sp / 500.0) * 500.0);
                            b->vel[0] *= snapped / sp;
                            b->vel[1] *= snapped / sp;
                        }
                    }
                }
            }
        }
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
        return true;
    }

    if (io.WantCaptureMouse || !mouseInView) {
        return false;
    }

    // hover detection, nearest first
    int hovered = -1;
    for (auto it = items.rbegin(); it != items.rend(); ++it) {
        if (it->visible && dist2(mouse, it->screen) <= (it->radius + 3.f) * (it->radius + 3.f)) {
            hovered = scene.bodies[it->index].id;
            break;
        }
    }
    const bool overHandle = handleValid && dist2(mouse, handle) < 12.f * 12.f;
    if (overHandle || hovered >= 0) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    }

    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        pressPos_[0] = mouse.x, pressPos_[1] = mouse.y;
        pressOnEmpty_ = false;
        if (overHandle) {
            drag_ = Drag::Velocity;
            shiftDrag_ = false;
            return true;
        }
        if (hovered >= 0) {
            selected = hovered;
            Body* b = scene.find(selected);
            if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                for (int i = 0; i < 3; ++i) {
                    cam.target[i] = float(b->pos[i]);
                }
                cam.distance = float(std::max(b->radius * 8.0, double(cam.distance) * 0.5));
                return true;
            }
            drag_ = Drag::Move;
            shiftDrag_ = false;
            planeZ_ = b->pos[2];
            double hit[3];
            if (pj.hitPlane(mouse.x, mouse.y, planeZ_, hit)) {
                grabOffset_[0] = hit[0] - b->pos[0];
                grabOffset_[1] = hit[1] - b->pos[1];
            } else {
                grabOffset_[0] = grabOffset_[1] = 0.0;
            }
            return true;
        }
        pressOnEmpty_ = true;
    }
    if (pressOnEmpty_ && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
        pressOnEmpty_ = false;
        const float moved = std::sqrt(dist2(mouse, ImVec2(pressPos_[0], pressPos_[1])));
        if (moved < 3.f) {
            selected = -1;
        }
    }

    // context menu
    if (hovered >= 0 && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
        selected = hovered;
        ImGui::OpenPopup("##bodymenu");
    }
    if (ImGui::BeginPopup("##bodymenu")) {
        Body* b = scene.find(selected);
        if (b) {
            ImGui::TextColored(kAccent, "%s", b->name.c_str());
            ImGui::Separator();
            if (ImGui::MenuItem("Focus camera", "double-click")) {
                for (int i = 0; i < 3; ++i) {
                    cam.target[i] = float(b->pos[i]);
                }
            }
            if (ImGui::MenuItem("Stop moving")) {
                b->vel[0] = b->vel[1] = b->vel[2] = 0.0;
            }
            if (ImGui::MenuItem("Duplicate", "Ctrl+D")) {
                duplicateSelected();
            }
            if (ImGui::MenuItem("Delete", "Del")) {
                deleteSelected();
            }
        }
        ImGui::EndPopup();
    }
    return false;
}

// ------------------------------------------------------------------ panel

void Editor::bodyProperties(Body& b, float uiScale) {
    const float labelW = 92.f * uiScale;
    auto row = [&](const char* label) {
        ImGui::TextUnformatted(label);
        ImGui::SameLine(labelW);
        ImGui::SetNextItemWidth(-1);
    };
    char name[128];
    std::snprintf(name, sizeof(name), "%s", b.name.c_str());
    row("Name");
    if (ImGui::InputText("##name", name, sizeof(name))) {
        b.name = name;
    }
    row("Type");
    if (ImGui::BeginCombo("##kind", kindInfo(b.kind).name)) {
        for (int k = 0; k < int(BodyKind::Count); ++k) {
            if (ImGui::Selectable(kindInfo(BodyKind(k)).name, int(b.kind) == k)) {
                b.kind = BodyKind(k);
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s", kindInfo(BodyKind(k)).description);
            }
        }
        ImGui::EndCombo();
    }
    float radius = float(b.radius / 1e3);
    row("Radius");
    if (ImGui::DragFloat("##radius", &radius, radius * 0.01f, 0.1f, 50000.f, "%.3g km", ImGuiSliderFlags_Logarithmic)) {
        b.radius = std::max(0.1, double(radius)) * 1e3;
    }
    float pos[3] = { float(b.pos[0] / 1e3), float(b.pos[1] / 1e3), float(b.pos[2] / 1e3) };
    row("Position");
    if (ImGui::DragFloat3("##pos", pos, std::max(radius * 0.05f, 0.01f), 0.f, 0.f, "%.4g")) {
        for (int k = 0; k < 3; ++k) {
            b.pos[k] = double(pos[k]) * 1e3;
        }
    }
    float vel[3] = { float(b.vel[0] / 1e3), float(b.vel[1] / 1e3), float(b.vel[2] / 1e3) };
    row("Velocity");
    if (ImGui::DragFloat3("##vel", vel, 0.01f, 0.f, 0.f, "%.3g")) {
        for (int k = 0; k < 3; ++k) {
            b.vel[k] = double(vel[k]) * 1e3;
        }
    }
    float spin = float(b.spin);
    row("Spin");
    if (ImGui::DragFloat("##spin", &spin, 0.05f, -100.f, 100.f, "%.2f rev/day")) {
        b.spin = spin;
    }
    ImGui::PushFont(gFontSmall);
    const double speed = std::sqrt(b.vel[0] * b.vel[0] + b.vel[1] * b.vel[1] + b.vel[2] * b.vel[2]);
    ImGui::PushTextWrapPos(0.f);
    ImGui::TextColored(kTextDim, "Units: km and km/s.  Speed %s.  Mass %s.", formatSpeed(speed).c_str(),
        formatMass(b.mass()).c_str());
    ImGui::PopTextWrapPos();
    ImGui::PopFont();

    // movement helpers: aim at / orbit another body
    if (scene.bodies.size() > 1) {
        Body* other = scene.find(aimTarget_);
        if (!other || other->id == b.id) {
            aimTarget_ = -1;
            for (const Body& o : scene.bodies) {
                if (o.id != b.id) {
                    aimTarget_ = o.id;
                    break;
                }
            }
            other = scene.find(aimTarget_);
        }
        ImGui::SeparatorText("Motion");
        row("Towards");
        if (ImGui::BeginCombo("##aim", other ? other->name.c_str() : "")) {
            for (const Body& o : scene.bodies) {
                if (o.id != b.id && ImGui::Selectable(o.name.c_str(), o.id == aimTarget_)) {
                    aimTarget_ = o.id;
                }
            }
            ImGui::EndCombo();
        }
        other = scene.find(aimTarget_);
        row("Speed");
        ImGui::DragFloat("##aimspeed", &aimSpeed_, 0.05f, 0.01f, 500.f, "%.2f km/s", ImGuiSliderFlags_Logarithmic);
        const float bw = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
        if (ImGui::Button("Aim at it", ImVec2(bw, 0)) && other) {
            double d[3], l = 0.0;
            for (int k = 0; k < 3; ++k) {
                d[k] = other->pos[k] - b.pos[k];
                l += d[k] * d[k];
            }
            l = std::sqrt(l);
            for (int k = 0; k < 3; ++k) {
                b.vel[k] = other->vel[k] + (l > 0 ? d[k] / l : 0.0) * aimSpeed_ * 1e3;
            }
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Send this body straight at the other one, at the chosen speed relative to it.");
        }
        ImGui::SameLine();
        if (ImGui::Button("Orbit it", ImVec2(bw, 0)) && other) {
            // circular orbit in the plane perpendicular to z, counter-clockwise
            const double G = 6.674e-11;
            double d[3] = { b.pos[0] - other->pos[0], b.pos[1] - other->pos[1], 0.0 };
            const double r = std::sqrt(d[0] * d[0] + d[1] * d[1]);
            if (r > 0) {
                const double v = std::sqrt(G * (other->mass() + b.mass()) / r);
                b.vel[0] = other->vel[0] - d[1] / r * v;
                b.vel[1] = other->vel[1] + d[0] / r * v;
                b.vel[2] = other->vel[2];
            }
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Give this body the velocity of a circular orbit around the other one.");
        }
    }

    ImGui::Spacing();
    const float bw = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
    if (ImGui::Button("Duplicate", ImVec2(bw, 0))) {
        duplicateSelected();
    }
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.45f, 0.16f, 0.16f, 0.9f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.62f, 0.20f, 0.20f, 1.0f));
    if (ImGui::Button("Delete", ImVec2(bw, 0))) {
        deleteSelected();
    }
    ImGui::PopStyleColor(2);
}

bool Editor::panel(float uiScale) {
    bool run = false;

    // ---- palette
    ImGui::SeparatorText("Add objects");
    ImGui::PushFont(gFontSmall);
    ImGui::TextColored(kTextDim, "Drag into the view, or click to add at the centre.");
    ImGui::PopFont();
    const float tileW = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
    const float tileH = 58.f * uiScale;
    for (int k = 0; k < int(BodyKind::Count); ++k) {
        const BodyKindInfo& info = kindInfo(BodyKind(k));
        ImGui::PushID(k);
        if (k % 2) {
            ImGui::SameLine();
        }
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const bool clicked = ImGui::Button("##tile", ImVec2(tileW, tileH));
        if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
            paletteDrag_ = k;
        }
        if (ImGui::IsItemHovered() && paletteDrag_ < 0) {
            ImGui::SetTooltip("%s", info.description);
        }
        if (clicked && paletteDrag_ < 0) {
            double at[3] = { lastTarget_[0], lastTarget_[1], 0.0 };
            if (!scene.bodies.empty()) {
                // keep clear of what is already at the centre
                at[1] += 3.0 * info.defaultRadius * double(scene.bodies.size());
            }
            addBody(BodyKind(k), at);
        }
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float r = tileH * 0.28f;
        drawSphere(dl, ImVec2(p.x + 12.f + r, p.y + tileH * 0.5f), r, info.color, 1.f);
        dl->AddText(ImVec2(p.x + 22.f + 2.f * r, p.y + tileH * 0.5f - ImGui::GetFontSize() * 0.5f),
            ImGui::GetColorU32(kText), info.name);
        ImGui::PopID();
    }
    if (paletteDrag_ >= 0) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    }

    // ---- object list
    ImGui::SeparatorText("Objects");
    const float listH = std::min(150.f * uiScale, (ImGui::GetTextLineHeightWithSpacing() + 4.f) *
                                                      float(std::max<std::size_t>(scene.bodies.size(), 2)) + 12.f);
    ImGui::BeginChild("objects", ImVec2(0, listH), ImGuiChildFlags_Borders);
    if (scene.bodies.empty()) {
        ImGui::TextColored(kTextDim, "No objects yet.");
    }
    for (const Body& b : scene.bodies) {
        ImGui::PushID(b.id);
        const ImVec2 p = ImGui::GetCursorScreenPos();
        char label[160];
        std::snprintf(label, sizeof(label), "     %s", b.name.c_str());
        if (ImGui::Selectable(label, b.id == selected)) {
            selected = b.id;
        }
        const float h = ImGui::GetTextLineHeight();
        ImGui::GetWindowDrawList()->AddCircleFilled(
            ImVec2(p.x + h * 0.6f, p.y + h * 0.5f), h * 0.32f, rgba(kindInfo(b.kind).color, 1.f));
        ImGui::SameLine(ImGui::GetContentRegionAvail().x - 70.f * uiScale);
        ImGui::TextColored(kTextDim, "%s", formatDistance(b.radius).c_str());
        ImGui::PopID();
    }
    ImGui::EndChild();

    // ---- properties of the selected body
    if (Body* b = scene.find(selected)) {
        ImGui::SeparatorText("Properties");
        bodyProperties(*b, uiScale);
    }

    // ---- simulation settings
    ImGui::SeparatorText("Simulation");
    int physics = int(scene.physics);
    ImGui::RadioButton("Deformable (SPH)", &physics, 0);
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Full hydrodynamics with material strength, fracture and self-gravity.");
    }
    ImGui::SameLine();
    ImGui::RadioButton("Rigid bodies", &physics, 1);
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Each body is a rigid aggregate of solid spheres moving under gravity (N-body).\n"
                          "Contacts are resolved as collisions between spheres. Good for orbits and\n"
                          "gentle encounters; uses a fixed time step of 1/300 of the run.");
    }
    scene.physics = Physics(physics);
    ImGui::SetNextItemWidth(-1);
    ImGui::SliderInt("##budget", &scene.particleBudget, 2000, 400000, "%d particles", ImGuiSliderFlags_Logarithmic);
    float duration = float(scene.duration);
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.55f);
    if (ImGui::DragFloat("##duration", &duration, std::max(duration * 0.01f, 0.1f), 1.f, 1e10f, "%.0f s",
            ImGuiSliderFlags_Logarithmic)) {
        scene.duration = std::max(1.0, double(duration));
    }
    ImGui::SameLine();
    ImGui::TextColored(kTextDim, "%s", formatTime(scene.duration).c_str());

    const Prediction& pred = prediction();
    if (!pred.impacts.empty()) {
        if (ImGui::Button("Fit duration to impacts", ImVec2(-1, 0))) {
            double last = 0.0;
            for (const Impact& im : pred.impacts) {
                last = std::max(last, im.time);
            }
            // leave time for the aftermath: a few crossing times of the larger body
            double rmax = 0.0;
            for (const Body& b : scene.bodies) {
                rmax = std::max(rmax, b.radius);
            }
            const double after = std::max(60.0, 4.0 * rmax / std::max(pred.impacts.front().speed, 1.0));
            scene.duration = std::ceil(last + after);
        }
    }
    ImGui::PushFont(gFontSmall);
    if (pred.impacts.empty()) {
        ImGui::TextColored(kTextDim, scene.bodies.size() > 1 ? "No impact predicted within the run time."
                                                            : "Add another body to set up a collision.");
    } else {
        for (const Impact& im : pred.impacts) {
            const Body* a = scene.find(im.a);
            const Body* b = scene.find(im.b);
            ImGui::TextColored(kWarn, "%s + %s", a ? a->name.c_str() : "?", b ? b->name.c_str() : "?");
            ImGui::TextColored(kTextDim, "  at %s, %s, %.0f deg from head-on", formatTime(im.time).c_str(),
                formatSpeed(im.speed).c_str(), im.angle);
        }
    }
    ImGui::PopFont();

    ImGui::Spacing();
    ImGui::BeginDisabled(scene.bodies.empty());
    if (accentButton("Run simulation", ImVec2(-1, 40.f * uiScale))) {
        run = true;
    }
    ImGui::EndDisabled();

    // ---- examples and files
    ImGui::Spacing();
    if (ImGui::CollapsingHeader("Examples and files")) {
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##example", exampleName(example_))) {
            for (int i = 0; i < exampleCount(); ++i) {
                if (ImGui::Selectable(exampleName(i), example_ == i)) {
                    example_ = i;
                }
            }
            ImGui::EndCombo();
        }
        if (ImGui::Button("Load example", ImVec2(-1, 0))) {
            load(makeExample(example_));
        }
        ImGui::Spacing();
        ImGui::SetNextItemWidth(-1);
        ImGui::InputText("##path", path_, sizeof(path_));
        const float bw = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
        if (ImGui::Button("Save scene", ImVec2(bw, 0))) {
            std::string err;
            fileError_ = !saveScene(scene, path_, err);
            fileMessage_ = fileError_ ? err : std::string("Saved.");
        }
        ImGui::SameLine();
        if (ImGui::Button("Open scene", ImVec2(bw, 0))) {
            std::string err;
            Scene s;
            fileError_ = !loadScene(s, path_, err);
            if (!fileError_) {
                load(s);
            }
            fileMessage_ = fileError_ ? err : std::string("Opened.");
        }
        if (!fileMessage_.empty()) {
            ImGui::PushFont(gFontSmall);
            ImGui::PushTextWrapPos(0.f);
            ImGui::TextColored(fileError_ ? kWarn : kTextDim, "%s", fileMessage_.c_str());
            ImGui::PopTextWrapPos();
            ImGui::PopFont();
        }
    }
    return run;
}

} // namespace Studio

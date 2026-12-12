#pragma once
// Sandbox editor: place bodies by dragging them into the view, move them in
// 3D, set their velocities with an arrow handle and preview trajectories and
// impacts before running the physics.

#include "Renderer.h"
#include "Scene.h"

#include <cstdint>
#include <string>

namespace Studio {

/// Screen-space description of the 3D view.
struct ViewRect {
    float width = 0, height = 0;                    ///< whole window (the 3D view fills it)
    float left = 0, top = 0, right = 0, bottom = 0;  ///< part not covered by panels
};

class Editor {
public:
    Editor();

    Scene scene;
    int selected = -1;  ///< body id, -1 for none

    /// Contents of the "Sandbox" tab. Returns true when the user asks to run the scene.
    bool panel(float uiScale);

    /// Draws grid, bodies, handles and predictions; handles mouse editing.
    /// Returns true while the editor owns the mouse (the camera must not orbit then).
    bool viewport(Camera& cam, const ViewRect& view, float uiScale);

    /// Delete / duplicate shortcuts.
    void shortcuts();

    /// Points the camera at the whole scene.
    void frame(Camera& cam) const;

    void load(const Scene& s);
    const Prediction& prediction();

private:
    enum class Drag { None, Move, Velocity };

    void addBody(BodyKind kind, const double pos[3]);
    void duplicateSelected();
    void deleteSelected();
    void bodyProperties(Body& b, float uiScale);
    std::uint64_t sceneHash() const;

    Prediction prediction_;
    std::uint64_t predictedHash_ = 0;

    int paletteDrag_ = -1;  ///< BodyKind being dragged from the palette
    Drag drag_ = Drag::None;
    bool shiftDrag_ = false;
    double planeZ_ = 0.0;
    double grabOffset_[3] = { 0, 0, 0 };
    float pressPos_[2] = { 0, 0 };
    bool pressOnEmpty_ = false;
    double lastTarget_[3] = { 0, 0, 0 };  ///< camera target, for click-to-add
    int example_ = 0;
    char path_[512] = {};
    std::string fileMessage_;
    bool fileError_ = false;
    int aimTarget_ = -1;
    float aimSpeed_ = 5.f;  ///< km/s
};

} // namespace Studio

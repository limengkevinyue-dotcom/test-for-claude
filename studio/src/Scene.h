#pragma once
// Sandbox scenes: bodies the user places by hand, plus a fast point-mass
// predictor that shows trajectories and impacts before the run starts.
// Units are SI (metres, seconds, kilograms) throughout.

#include <string>
#include <vector>

namespace Studio {

enum class BodyKind { Asteroid = 0, IcyBody, IronBody, Planet, Count };

struct BodyKindInfo {
    const char* name;
    const char* description;
    int material;          ///< Sph::MaterialEnum
    double density;        ///< kg/m^3, for the predictor and the mass readout
    double defaultRadius;  ///< m
    float color[3];        ///< editor colour
    bool equilibrium;      ///< start in hydrostatic equilibrium (large, self-gravitating bodies)
};

const BodyKindInfo& kindInfo(BodyKind k);

enum class Physics { Deformable = 0, RigidBodies = 1 };

struct Body {
    int id = 0;
    std::string name;
    BodyKind kind = BodyKind::Asteroid;
    double radius = 50e3;
    double pos[3] = { 0, 0, 0 };
    double vel[3] = { 0, 0, 0 };
    double spin = 0.0;  ///< rotations per day about the z axis

    double mass() const;
};

struct Scene {
    std::vector<Body> bodies;
    Physics physics = Physics::Deformable;
    int particleBudget = 20000;
    double duration = 3600.0;
    int nextId = 1;

    Body& add(BodyKind kind, const double pos[3]);
    Body* find(int id);
    void remove(int id);
    int indexOf(int id) const;
    /// Particles given to each body: the budget split by volume (at least 300 each).
    std::vector<int> particleCounts() const;
};

struct Impact {
    int a, b;          ///< body ids
    double time;       ///< s
    double speed;      ///< relative speed at contact, m/s
    double angle;      ///< degrees: 0 = head-on, 90 = grazing
    double pos[3];     ///< contact point
};

struct Prediction {
    std::vector<std::vector<float>> paths;  ///< per body: xyz triples
    std::vector<Impact> impacts;
    double horizon = 0.0;
};

/// Integrates the bodies as gravitating point masses over the scene duration.
/// Bodies stop at their first contact, which is reported as an impact.
Prediction predict(const Scene& scene, int samples = 400);

std::string formatDistance(double metres);
std::string formatSpeed(double metresPerSecond);
std::string formatMass(double kg);

} // namespace Studio

namespace Studio {

/// Plain-text scene files (one body per line), so scenes can be saved and shared.
bool saveScene(const Scene& scene, const std::string& path, std::string& error);
bool loadScene(Scene& scene, const std::string& path, std::string& error);

/// Ready-made scenes to start from.
int exampleCount();
const char* exampleName(int i);
Scene makeExample(int i);

} // namespace Studio

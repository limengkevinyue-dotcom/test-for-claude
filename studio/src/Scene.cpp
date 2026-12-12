#include "Scene.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace Studio {

namespace {
constexpr double kG = 6.674e-11;
constexpr double kPi = 3.14159265358979323846;
// Sph::MaterialEnum values: BASALT, IRON, ICE, OLIVINE
constexpr int kBasalt = 0, kIron = 1, kIce = 2, kOlivine = 3;
} // namespace

const BodyKindInfo& kindInfo(BodyKind k) {
    static const BodyKindInfo info[] = {
        { "Asteroid", "Rocky body (basalt) with strength and fracture.", kBasalt, 2700.0, 50e3,
            { 0.78f, 0.66f, 0.55f }, false },
        { "Icy body", "Comet- or moon-like body made of water ice.", kIce, 917.0, 50e3,
            { 0.62f, 0.82f, 1.00f }, false },
        { "Iron body", "Dense metallic body, like a planetary core fragment.", kIron, 7800.0, 20e3,
            { 0.72f, 0.74f, 0.80f }, false },
        { "Planet", "Large olivine body in hydrostatic equilibrium; its own gravity dominates.", kOlivine,
            3300.0, 1500e3, { 0.90f, 0.55f, 0.35f }, true },
    };
    return info[std::max(0, std::min(int(k), int(BodyKind::Count) - 1))];
}

double Body::mass() const {
    return kindInfo(kind).density * 4.0 / 3.0 * kPi * radius * radius * radius;
}

Body& Scene::add(BodyKind kind, const double p[3]) {
    Body b;
    b.id = nextId++;
    b.kind = kind;
    b.radius = kindInfo(kind).defaultRadius;
    std::copy(p, p + 3, b.pos);
    int n = 0;
    for (const Body& o : bodies) {
        n += o.kind == kind;
    }
    char name[64];
    std::snprintf(name, sizeof(name), "%s %d", kindInfo(kind).name, n + 1);
    b.name = name;
    bodies.push_back(b);
    return bodies.back();
}

int Scene::indexOf(int id) const {
    for (std::size_t i = 0; i < bodies.size(); ++i) {
        if (bodies[i].id == id) {
            return int(i);
        }
    }
    return -1;
}

Body* Scene::find(int id) {
    const int i = indexOf(id);
    return i < 0 ? nullptr : &bodies[i];
}

void Scene::remove(int id) {
    const int i = indexOf(id);
    if (i >= 0) {
        bodies.erase(bodies.begin() + i);
    }
}

std::vector<int> Scene::particleCounts() const {
    std::vector<int> n(bodies.size(), 0);
    double total = 0.0;
    for (const Body& b : bodies) {
        total += b.radius * b.radius * b.radius;
    }
    for (std::size_t i = 0; i < bodies.size(); ++i) {
        const double share = total > 0 ? bodies[i].radius * bodies[i].radius * bodies[i].radius / total : 0.0;
        n[i] = std::max(300, int(std::lround(share * particleBudget)));
    }
    return n;
}

Prediction predict(const Scene& scene, int samples) {
    Prediction pr;
    const std::size_t n = scene.bodies.size();
    pr.paths.assign(n, {});
    pr.horizon = scene.duration;
    if (n == 0 || scene.duration <= 0.0) {
        return pr;
    }
    struct State {
        double x[3], v[3], m, r;
        bool alive;
    };
    std::vector<State> s(n);
    for (std::size_t i = 0; i < n; ++i) {
        const Body& b = scene.bodies[i];
        for (int k = 0; k < 3; ++k) {
            s[i].x[k] = b.pos[k];
            s[i].v[k] = b.vel[k];
        }
        s[i].m = b.mass();
        s[i].r = b.radius;
        s[i].alive = true;
    }

    auto accel = [&](std::vector<double>& a) {
        a.assign(3 * n, 0.0);
        for (std::size_t i = 0; i < n; ++i) {
            for (std::size_t j = i + 1; j < n; ++j) {
                double d[3], d2 = 0.0;
                for (int k = 0; k < 3; ++k) {
                    d[k] = s[j].x[k] - s[i].x[k];
                    d2 += d[k] * d[k];
                }
                const double soft = 0.25 * (s[i].r + s[j].r) * (s[i].r + s[j].r);
                const double inv = 1.0 / std::pow(d2 + soft, 1.5);
                for (int k = 0; k < 3; ++k) {
                    a[3 * i + k] += kG * s[j].m * d[k] * inv;
                    a[3 * j + k] -= kG * s[i].m * d[k] * inv;
                }
            }
        }
    };

    const int substeps = 8;
    const double dt = scene.duration / double(samples * substeps);
    std::vector<double> acc;
    accel(acc);
    for (std::size_t i = 0; i < n; ++i) {
        pr.paths[i].insert(pr.paths[i].end(), { float(s[i].x[0]), float(s[i].x[1]), float(s[i].x[2]) });
    }
    double t = 0.0;
    for (int step = 0; step < samples; ++step) {
        for (int sub = 0; sub < substeps; ++sub) {
            // kick-drift-kick leapfrog
            for (std::size_t i = 0; i < n; ++i) {
                if (!s[i].alive) {
                    continue;
                }
                for (int k = 0; k < 3; ++k) {
                    s[i].v[k] += 0.5 * dt * acc[3 * i + k];
                    s[i].x[k] += dt * s[i].v[k];
                }
            }
            accel(acc);
            for (std::size_t i = 0; i < n; ++i) {
                if (!s[i].alive) {
                    continue;
                }
                for (int k = 0; k < 3; ++k) {
                    s[i].v[k] += 0.5 * dt * acc[3 * i + k];
                }
            }
            t += dt;
            // contacts
            for (std::size_t i = 0; i < n; ++i) {
                for (std::size_t j = i + 1; j < n; ++j) {
                    if (!s[i].alive || !s[j].alive) {
                        continue;
                    }
                    double d[3], dv[3], dist2 = 0.0;
                    for (int k = 0; k < 3; ++k) {
                        d[k] = s[j].x[k] - s[i].x[k];
                        dv[k] = s[j].v[k] - s[i].v[k];
                        dist2 += d[k] * d[k];
                    }
                    const double rr = s[i].r + s[j].r;
                    if (dist2 > rr * rr) {
                        continue;
                    }
                    const double dist = std::sqrt(dist2);
                    const double speed = std::sqrt(dv[0] * dv[0] + dv[1] * dv[1] + dv[2] * dv[2]);
                    double cosA = 1.0;
                    if (speed > 0 && dist > 0) {
                        cosA = std::fabs(d[0] * dv[0] + d[1] * dv[1] + d[2] * dv[2]) / (speed * dist);
                    }
                    Impact im;
                    im.a = scene.bodies[i].id;
                    im.b = scene.bodies[j].id;
                    im.time = t;
                    im.speed = speed;
                    im.angle = std::acos(std::min(1.0, cosA)) * 180.0 / kPi;
                    const double f = s[i].r / std::max(rr, 1e-9);
                    for (int k = 0; k < 3; ++k) {
                        im.pos[k] = s[i].x[k] + d[k] * f;
                    }
                    pr.impacts.push_back(im);
                    s[i].alive = s[j].alive = false;
                }
            }
        }
        for (std::size_t i = 0; i < n; ++i) {
            if (s[i].alive) {
                pr.paths[i].insert(pr.paths[i].end(), { float(s[i].x[0]), float(s[i].x[1]), float(s[i].x[2]) });
            }
        }
    }
    // end each stopped path at its contact position
    for (std::size_t i = 0; i < n; ++i) {
        if (!s[i].alive) {
            pr.paths[i].insert(pr.paths[i].end(), { float(s[i].x[0]), float(s[i].x[1]), float(s[i].x[2]) });
        }
    }
    return pr;
}

std::string formatDistance(double m) {
    char buf[48];
    const double a = std::fabs(m);
    if (a < 1e3) {
        std::snprintf(buf, sizeof(buf), "%.0f m", m);
    } else if (a < 1e7) {
        std::snprintf(buf, sizeof(buf), "%.4g km", m / 1e3);
    } else if (a < 1.496e10) {
        std::snprintf(buf, sizeof(buf), "%.4g thousand km", m / 1e6);
    } else {
        std::snprintf(buf, sizeof(buf), "%.3g au", m / 1.496e11);
    }
    return buf;
}

std::string formatSpeed(double v) {
    char buf[48];
    if (std::fabs(v) < 1e3) {
        std::snprintf(buf, sizeof(buf), "%.3g m/s", v);
    } else {
        std::snprintf(buf, sizeof(buf), "%.3g km/s", v / 1e3);
    }
    return buf;
}

std::string formatMass(double kg) {
    char buf[48];
    const double earth = 5.972e24;
    if (kg > 1e-3 * earth) {
        std::snprintf(buf, sizeof(buf), "%.3g Earth masses", kg / earth);
    } else {
        std::snprintf(buf, sizeof(buf), "%.3g kg", kg);
    }
    return buf;
}

} // namespace Studio

#include <fstream>
#include <sstream>

namespace Studio {

bool saveScene(const Scene& scene, const std::string& path, std::string& error) {
    std::ofstream out(path);
    if (!out) {
        error = "Cannot write " + path;
        return false;
    }
    out.precision(17);
    out << "opensph-studio-scene 1\n";
    out << "physics " << int(scene.physics) << "\n";
    out << "particles " << scene.particleBudget << "\n";
    out << "duration " << scene.duration << "\n";
    out << "# body kind radius[m] x y z[m] vx vy vz[m/s] spin[rev/day] name\n";
    for (const Body& b : scene.bodies) {
        out << "body " << int(b.kind) << ' ' << b.radius << ' ' << b.pos[0] << ' ' << b.pos[1] << ' ' << b.pos[2]
            << ' ' << b.vel[0] << ' ' << b.vel[1] << ' ' << b.vel[2] << ' ' << b.spin << ' ' << b.name << "\n";
    }
    if (!out) {
        error = "Write error on " + path;
        return false;
    }
    return true;
}

bool loadScene(Scene& scene, const std::string& path, std::string& error) {
    std::ifstream in(path);
    if (!in) {
        error = "Cannot open " + path;
        return false;
    }
    std::string header;
    std::getline(in, header);
    if (header.rfind("opensph-studio-scene", 0) != 0) {
        error = path + " is not an OpenSPH Studio scene file";
        return false;
    }
    Scene s;
    s.bodies.clear();
    std::string line;
    int lineNo = 1;
    while (std::getline(in, line)) {
        ++lineNo;
        if (line.empty() || line[0] == '#') {
            continue;
        }
        std::istringstream ls(line);
        std::string key;
        ls >> key;
        if (key == "physics") {
            int p = 0;
            ls >> p;
            s.physics = p == 1 ? Physics::RigidBodies : Physics::Deformable;
        } else if (key == "particles") {
            ls >> s.particleBudget;
        } else if (key == "duration") {
            ls >> s.duration;
        } else if (key == "body") {
            Body b;
            int kind = 0;
            ls >> kind >> b.radius >> b.pos[0] >> b.pos[1] >> b.pos[2] >> b.vel[0] >> b.vel[1] >> b.vel[2] >> b.spin;
            if (!ls || kind < 0 || kind >= int(BodyKind::Count) || !(b.radius > 0.0)) {
                error = path + ": bad body on line " + std::to_string(lineNo);
                return false;
            }
            b.kind = BodyKind(kind);
            std::getline(ls >> std::ws, b.name);
            if (b.name.empty()) {
                b.name = kindInfo(b.kind).name;
            }
            b.id = s.nextId++;
            s.bodies.push_back(b);
        }
    }
    s.particleBudget = std::max(1000, std::min(s.particleBudget, 1000000));
    if (!(s.duration > 0.0)) {
        s.duration = 600.0;
    }
    scene = s;
    return true;
}

int exampleCount() {
    return 5;
}

const char* exampleName(int i) {
    static const char* names[] = { "Head-on asteroid impact", "Oblique impact (45 degrees)", "Icy body hits iron core",
        "Moonlet grazing a planet", "Empty scene" };
    return names[std::max(0, std::min(i, exampleCount() - 1))];
}

Scene makeExample(int i) {
    Scene s;
    const double origin[3] = { 0, 0, 0 };
    switch (i) {
    case 0: {
        Body& t = s.add(BodyKind::Asteroid, origin);
        t.name = "Target";
        const double p[3] = { -400e3, 0, 0 };
        Body& m = s.add(BodyKind::Asteroid, p);
        m.name = "Impactor";
        m.radius = 15e3;
        m.vel[0] = 5e3;
        s.duration = 200.0;
        break;
    }
    case 1: {
        Body& t = s.add(BodyKind::Asteroid, origin);
        t.name = "Target";
        // offset by (R + r) sin 45 deg perpendicular to the motion
        const double p[3] = { -400e3, 65e3 * 0.7071, 0 };
        Body& m = s.add(BodyKind::Asteroid, p);
        m.name = "Impactor";
        m.radius = 15e3;
        m.vel[0] = 5e3;
        s.duration = 200.0;
        break;
    }
    case 2: {
        Body& t = s.add(BodyKind::IronBody, origin);
        t.name = "Iron core";
        t.radius = 40e3;
        const double p[3] = { 0, -300e3, 40e3 };
        Body& m = s.add(BodyKind::IcyBody, p);
        m.name = "Comet";
        m.radius = 20e3;
        m.vel[1] = 4e3;
        m.vel[2] = -0.53e3;
        s.duration = 200.0;
        break;
    }
    case 3: {
        Body& pl = s.add(BodyKind::Planet, origin);
        pl.name = "Planet";
        const double p[3] = { -6000e3, 1500e3, 0 };
        Body& m = s.add(BodyKind::Asteroid, p);
        m.name = "Moonlet";
        m.radius = 300e3;
        m.vel[0] = 2.2e3;
        s.physics = Physics::Deformable;
        s.duration = 6000.0;
        break;
    }
    default:
        break;
    }
    return s;
}

} // namespace Studio

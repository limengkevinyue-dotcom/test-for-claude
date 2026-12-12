#include "Simulation.h"

#include "Sph.h"
#include "io/FileManager.h"
#include "run/Node.h"
#include "run/jobs/Presets.h"

#include <chrono>

namespace Studio {

using namespace Sph;

const char* fieldName(Field f) {
    switch (f) {
    case Field::Speed:
        return "Velocity";
    case Field::Density:
        return "Density";
    case Field::Damage:
        return "Damage";
    case Field::Energy:
        return "Specific energy";
    case Field::Body:
        return "Body";
    default:
        return "?";
    }
}

const std::vector<Scenario>& scenarios() {
    static const std::vector<Scenario> list = {
        { "Asteroid collision",
            "A 20 km impactor hits a 100 km asteroid at 5 km/s. Smoothed-particle hydrodynamics "
            "with fracture and damage.",
            int(Presets::Id::COLLISION), 10000, 200000, 1, 0.5f, 1.0f },
        { "Impact & reaccumulation",
            "Collision followed by gravitational reaccumulation of the fragments into a family of "
            "new bodies (two stages).",
            int(Presets::Id::FRAGMENTATION_REACCUMULATION), 10000, 200000, 1, 0.5f, 1.0f },
        { "Cratering", "An impactor carves a crater into a flat target surface.",
            int(Presets::Id::CRATERING), 10000, 200000, 1, 0.5f, 1.0f },
        { "Planetesimal merger", "Two self-gravitating planetesimals collide and merge.",
            int(Presets::Id::PLANETESIMAL_MERGING), 10000, 200000, 1, 0.5f, 1.0f },
        { "Galaxy collision", "Two disk galaxies with dark-matter halos pass through each other (N-body).",
            int(Presets::Id::GALAXY_COLLISION), 10000, 500000, 0, 1.5f, 1.0f },
        { "Accretion disk", "Gas spiralling onto a central body.", int(Presets::Id::ACCRETION_DISK), 10000,
            200000, 0, 1.0f, 0.6f },
        { "Planet formation", "Planetesimals in a protoplanetary disk grow by collisions (N-body).",
            int(Presets::Id::PLANET_FORMATION), 10000, 200000, 1, 1.0f, 1.0f },
        { "Solar system", "The Sun and planets on their orbits (N-body).", int(Presets::Id::SOLAR_SYSTEM), 1000,
            50000, 0, 1.0f, 1.0f },
    };
    return list;
}

static double nowSeconds() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

namespace {

/// Converts OpenSPH storage into a float snapshot.
Snapshot makeSnapshot(const Storage& storage, const Statistics& stats) {
    Snapshot s;
    if (stats.has(StatisticsId::RUN_TIME)) {
        s.time = stats.get<Float>(StatisticsId::RUN_TIME);
    }
    if (stats.has(StatisticsId::TIMESTEP_VALUE)) {
        s.timestep = stats.get<Float>(StatisticsId::TIMESTEP_VALUE);
    }
    if (stats.has(StatisticsId::RELATIVE_PROGRESS)) {
        s.progress = stats.get<Float>(StatisticsId::RELATIVE_PROGRESS);
    }
    if (stats.has(StatisticsId::INDEX)) {
        s.step = stats.get<int>(StatisticsId::INDEX);
    }
    if (storage.empty() || !storage.has(QuantityId::POSITION)) {
        return s;
    }

    ArrayView<const Vector> r = storage.getValue<Vector>(QuantityId::POSITION);
    const Size n = r.size();
    s.pos.resize(4 * n);
    for (Size i = 0; i < n; ++i) {
        s.pos[4 * i + 0] = float(r[i][X]);
        s.pos[4 * i + 1] = float(r[i][Y]);
        s.pos[4 * i + 2] = float(r[i][Z]);
        s.pos[4 * i + 3] = float(r[i][H]);
    }

    auto scalar = [&](Field f, QuantityId id) {
        if (!storage.has(id)) {
            return;
        }
        ArrayView<const Float> q = storage.getValue<Float>(id);
        auto& out = s.fields[int(f)];
        out.resize(n);
        for (Size i = 0; i < n; ++i) {
            out[i] = float(q[i]);
        }
        s.hasField[int(f)] = true;
    };

    if (storage.getQuantity(QuantityId::POSITION).getOrderEnum() != OrderEnum::ZERO) {
        ArrayView<const Vector> v = storage.getDt<Vector>(QuantityId::POSITION);
        auto& out = s.fields[int(Field::Speed)];
        out.resize(n);
        for (Size i = 0; i < n; ++i) {
            out[i] = float(getLength(v[i]));
        }
        s.hasField[int(Field::Speed)] = true;
    }
    scalar(Field::Density, QuantityId::DENSITY);
    scalar(Field::Damage, QuantityId::DAMAGE);
    scalar(Field::Energy, QuantityId::ENERGY);
    if (storage.has(QuantityId::FLAG)) {
        ArrayView<const Size> flag = storage.getValue<Size>(QuantityId::FLAG);
        auto& out = s.fields[int(Field::Body)];
        out.resize(n);
        for (Size i = 0; i < n; ++i) {
            out[i] = float(flag[i]);
        }
        s.hasField[int(Field::Body)] = true;
    }
    return s;
}

class Callbacks : public IJobCallbacks {
    Simulation& sim;

public:
    explicit Callbacks(Simulation& sim)
        : sim(sim) {}

    void onStart(const IJob& job) override {
        sim.nextStage(job.instanceName().toAscii().cstr());
    }
    void onEnd(const Storage& storage, const Statistics& stats) override {
        if (!storage.empty()) {
            Snapshot s = makeSnapshot(storage, stats);
            s.progress = 1.0;
            sim.publish(std::move(s));
        }
    }
    void onSetUp(const Storage& storage, Statistics& stats) override {
        sim.publish(makeSnapshot(storage, stats));
    }
    void onTimeStep(const Storage& storage, Statistics& stats) override {
        sim.publish(makeSnapshot(storage, stats));
        sim.waitWhilePaused();
    }
    bool shouldAbortRun() const override {
        return sim.aborting();
    }
};

} // namespace

Simulation::~Simulation() {
    stop();
}

void Simulation::start(int scenarioIndex, int particleCount, double durationOverride) {
    stop();
    abort_ = false;
    paused_ = false;
    {
        std::lock_guard<std::mutex> lock(dataMutex_);
        latest_ = Snapshot{};
        ++version_;
        stage_ = "Preparing";
        error_.clear();
        startWall_ = nowSeconds();
    }
    state_ = RunState::Preparing;

    const Scenario sc = scenarios().at(scenarioIndex);
    worker_ = std::thread([this, sc, particleCount, durationOverride] {
        try {
            UniqueNameManager names;
            SharedPtr<JobNode> node = Presets::make(Presets::Id(sc.presetId), names, Size(particleCount));
            // No console log: the app shows progress itself, and OpenSPH's standard log
            // writer crashes on pure N-body runs (it reads neighbour statistics that only
            // SPH solvers produce). Verbosity 0 selects OpenSPH's null log writer.
            node->enumerate([](SharedPtr<JobNode> n, Size) {
                VirtualSettings vs = n->getSettings();
                try {
                    vs.set(RunSettingsId::RUN_LOGGER_VERBOSITY, 0);
                    vs.set(RunSettingsId::RUN_LOGGER, EnumWrapper(LoggerEnum::NONE));
                } catch (const std::exception&) {
                    // not a simulation node
                }
            });
            if (durationOverride > 0.0) {
                VirtualSettings settings = node->getSettings();
                settings.set(RunSettingsId::RUN_END_TIME, Float(durationOverride));
            }
            RunSettings globals = EMPTY_SETTINGS;
            globals.set(RunSettingsId::RUN_THREAD_CNT, 0);
            globals.set(RunSettingsId::RUN_THREAD_GRANULARITY, 1000);
            globals.set(RunSettingsId::RUN_RNG, RngEnum::UNIFORM);
            globals.set(RunSettingsId::RUN_RNG_SEED, 1234);
            globals.set(RunSettingsId::SPH_KERNEL, KernelEnum::CUBIC_SPLINE);
            globals.set(RunSettingsId::GENERATE_UVWS, false);

            Callbacks callbacks(*this);
            state_ = RunState::Running;
            node->run(globals, callbacks);
            state_ = abort_ ? RunState::Idle : RunState::Finished;
        } catch (const std::exception& e) {
            std::lock_guard<std::mutex> lock(dataMutex_);
            error_ = e.what();
            state_ = RunState::Failed;
        }
        if (state_ == RunState::Finished) {
            setStage("Finished");
        }
    });
}

void Simulation::pause(bool paused) {
    if (state_ != RunState::Running && state_ != RunState::Paused) {
        return;
    }
    paused_ = paused;
    state_ = paused ? RunState::Paused : RunState::Running;
    pauseCv_.notify_all();
}

void Simulation::stop() {
    abort_ = true;
    paused_ = false;
    pauseCv_.notify_all();
    join();
    if (state_ != RunState::Failed) {
        state_ = RunState::Idle;
    }
}

void Simulation::join() {
    if (worker_.joinable()) {
        worker_.join();
    }
}

bool Simulation::waitWhilePaused() {
    std::unique_lock<std::mutex> lock(pauseMutex_);
    pauseCv_.wait(lock, [this] { return !paused_.load() || abort_.load(); });
    return abort_;
}

void Simulation::publish(Snapshot&& snap) {
    std::lock_guard<std::mutex> lock(dataMutex_);
    latest_ = std::move(snap);
    ++version_;
}

bool Simulation::fetch(Snapshot& out, std::uint64_t& lastSeen) {
    std::lock_guard<std::mutex> lock(dataMutex_);
    if (version_ == lastSeen) {
        return false;
    }
    lastSeen = version_;
    out = latest_;  // copy: the worker may publish again before the UI renders
    return true;
}

void Simulation::nextStage(const std::string& s) {
    setStage(s);
    ++stageIndex_;
}

void Simulation::setStage(const std::string& s) {
    std::lock_guard<std::mutex> lock(dataMutex_);
    stage_ = s;
}

std::string Simulation::stage() const {
    std::lock_guard<std::mutex> lock(dataMutex_);
    return stage_;
}

std::string Simulation::error() const {
    std::lock_guard<std::mutex> lock(dataMutex_);
    return error_;
}

double Simulation::wallclock() const {
    std::lock_guard<std::mutex> lock(dataMutex_);
    return startWall_ > 0.0 ? nowSeconds() - startWall_ : 0.0;
}

} // namespace Studio

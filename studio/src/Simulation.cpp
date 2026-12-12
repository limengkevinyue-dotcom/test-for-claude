#include "Simulation.h"

#include "Sph.h"
#include "gravity/AggregateSolver.h"
#include "gravity/Handoff.h"
#include "io/FileManager.h"
#include "run/Node.h"
#include "run/jobs/InitialConditionJobs.h"
#include "run/jobs/MaterialJobs.h"
#include "run/jobs/ParticleJobs.h"
#include "run/jobs/Presets.h"
#include "run/jobs/SimulationJobs.h"
#include "sph/Materials.h"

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

void Simulation::reset() {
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
}

template <typename Build>
void Simulation::launch(Build build, double durationOverride) {
    worker_ = std::thread([this, build, durationOverride] {
        try {
            UniqueNameManager names;
            SharedPtr<JobNode> node = build(names);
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

void Simulation::start(int scenarioIndex, int particleCount, double durationOverride) {
    reset();
    const Scenario sc = scenarios().at(scenarioIndex);
    launch(
        [sc, particleCount](UniqueNameManager& names) {
            return Presets::make(Presets::Id(sc.presetId), names, Size(particleCount));
        },
        durationOverride);
}

namespace {

/// Converts SPH particles into solid spheres like OpenSPH's handoff job, but keeps
/// each body separate (its own material and flag) so it can become one rigid aggregate.
class RigidHandoffJob : public IParticleJob {
public:
    using IParticleJob::IParticleJob;

    String className() const override {
        return "studio rigid handoff";
    }
    UnorderedMap<String, ExtJobType> getSlots() const override {
        return { { "particles", JobType::PARTICLES } };
    }
    VirtualSettings getSettings() override {
        VirtualSettings connector;
        addGenericCategory(connector, instName);
        return connector;
    }
    void evaluate(const RunSettings& UNUSED(global), IRunCallbacks& UNUSED(callbacks)) override {
        Storage input = std::move(this->getInput<ParticleData>("particles")->storage);
        HandoffParams params;
        params.radiusType = HandoffRadius::EQUAL_VOLUME;
        params.removeSublimated = false;  // keep particle order so the bodies line up
        const Storage all = smoothedToSolidHandoff(input, params);
        ArrayView<const Vector> r = all.getValue<Vector>(QuantityId::POSITION);
        ArrayView<const Vector> v = all.getDt<Vector>(QuantityId::POSITION);
        ArrayView<const Float> m = all.getValue<Float>(QuantityId::MASS);
        const bool hasFlags = input.has(QuantityId::FLAG);

        // One storage material per body: OpenSPH's aggregate solver turns each
        // material into one rigid aggregate.
        Storage spheres;
        for (Size matId = 0; matId < input.getMaterialCnt(); ++matId) {
            const IndexSequence seq = input.getMaterial(matId).sequence();
            Array<Vector> rs, vs;
            Array<Float> ms;
            Array<Size> fs;
            for (Size i : seq) {
                rs.push(r[i]);
                vs.push(v[i]);
                ms.push(m[i]);
                fs.push(hasFlags ? input.getValue<Size>(QuantityId::FLAG)[i] : matId);
            }
            Storage body(makeAuto<NullMaterial>(EMPTY_SETTINGS));
            body.insert<Vector>(QuantityId::POSITION, OrderEnum::SECOND, std::move(rs));
            body.getDt<Vector>(QuantityId::POSITION) = std::move(vs);
            body.insert<Float>(QuantityId::MASS, OrderEnum::ZERO, std::move(ms));
            body.insert<Size>(QuantityId::FLAG, OrderEnum::ZERO, std::move(fs));
            if (spheres.empty()) {
                spheres = std::move(body);
            } else {
                spheres.merge(std::move(body));
            }
        }
        result = makeShared<ParticleData>();
        result->storage = std::move(spheres);
    }
};

SharedPtr<JobNode> buildScene(const Scene& scene, UniqueNameManager& names) {
    if (scene.bodies.empty()) {
        throw std::runtime_error("The scene has no bodies. Add at least one object first.");
    }
    const std::vector<int> counts = scene.particleCounts();
    const EnumWrapper forces = EnumWrapper::fromFlags(
        ForceEnum::PRESSURE | ForceEnum::SOLID_STRESS | ForceEnum::SELF_GRAVITY);
    const EnumWrapper criteria =
        EnumWrapper::fromFlags(TimeStepCriterionEnum::COURANT | TimeStepCriterionEnum::DIVERGENCE);

    std::vector<SharedPtr<JobNode>> placed;
    for (std::size_t i = 0; i < scene.bodies.size(); ++i) {
        const Body& b = scene.bodies[i];
        const BodyKindInfo& info = kindInfo(b.kind);
        const String label = String::fromAscii(b.name.c_str());

        BodySettings params = getMaterial(MaterialEnum(info.material))->getParams();
        params.set(BodySettingsId::ENERGY, 0._f);
        if (info.equilibrium) {
            // Large bodies are held together by gravity; strength would only stiffen the run.
            params.set(BodySettingsId::RHEOLOGY_YIELDING, YieldingEnum::DUST);
        }
        SharedPtr<JobNode> material = makeNode<MaterialJob>(names.getName(label + " material"), params);

        SharedPtr<JobNode> ic = makeNode<MonolithicBodyIc>(names.getName(label));
        VirtualSettings icSettings = ic->getSettings();
        icSettings.set("useMaterialSlot", true);
        icSettings.set(BodySettingsId::BODY_RADIUS, Float(b.radius / 1.e3));  // km
        icSettings.set(BodySettingsId::PARTICLE_COUNT, counts[i]);
        icSettings.set(BodySettingsId::INITIAL_DISTRIBUTION,
            EnumWrapper(DistributionEnum::PARAMETRIZED_SPIRALING));
        material->connect(ic, "material");

        SharedPtr<JobNode> last = ic;
        if (info.equilibrium) {
            SharedPtr<JobNode> eq = makeNode<EquilibriumDensityIc>(names.getName(label + " equilibrium"));
            last->connect(eq, "particles");
            last = eq;
        }

        SharedPtr<JobNode> tr = makeNode<TransformParticlesJob>(names.getName(label + " placement"));
        VirtualSettings trSettings = tr->getSettings();
        trSettings.set("offset", Vector(b.pos[0], b.pos[1], b.pos[2]) / 1.e3_f);             // km
        trSettings.set("velocity_offset", Vector(b.vel[0], b.vel[1], b.vel[2]) / 1.e3_f);    // km/s
        trSettings.set("spin", Vector(0._f, 0._f, Float(b.spin)));                         // rev/day
        last->connect(tr, "particles");
        placed.push_back(tr);
    }

    SharedPtr<JobNode> joined = placed.front();
    if (placed.size() > 1) {
        joined = makeNode<MultiJoinParticlesJob>(names.getName("scene"));
        VirtualSettings js = joined->getSettings();
        js.set("slot_cnt", int(placed.size()));
        js.set("com", false);
        js.set("unique_flags", true);
        for (std::size_t i = 0; i < placed.size(); ++i) {
            placed[i]->connect(joined, "particles " + toString(i + 1));
        }
    }

    if (scene.physics == Physics::RigidBodies) {
        SharedPtr<JobNode> handoff = makeNode<RigidHandoffJob>(names.getName("to rigid bodies"));
        joined->connect(handoff, "particles");
        RunSettings settings = EMPTY_SETTINGS;
        // Each body is one rigid aggregate of spheres (OpenSPH's aggregate solver);
        // aggregates that touch stick together.
        settings.set(RunSettingsId::NBODY_AGGREGATES_ENABLE, true)
            .set(RunSettingsId::NBODY_AGGREGATES_SOURCE, AggregateEnum::MATERIALS)
            .set(RunSettingsId::RUN_END_TIME, Float(scene.duration))
            .set(RunSettingsId::TIMESTEPPING_MAX_TIMESTEP, Float(scene.duration / 300.0));
        SharedPtr<JobNode> run = makeNode<NBodyJob>(names.getName("gravity"), settings);
        handoff->connect(run, "particles");
        return run;
    }

    SharedPtr<JobNode> run = makeNode<SphJob>(names.getName("simulation"));
    VirtualSettings rs = run->getSettings();
    rs.set(RunSettingsId::SPH_SOLVER_FORCES, forces);
    rs.set(RunSettingsId::TIMESTEPPING_CRITERION, criteria);
    rs.set(RunSettingsId::RUN_END_TIME, Float(scene.duration));
    rs.set(RunSettingsId::TIMESTEPPING_MAX_TIMESTEP, Float(scene.duration / 300.0));
    joined->connect(run, "particles");
    return run;
}

} // namespace

void Simulation::startScene(const Scene& scene) {
    reset();
    launch([scene](UniqueNameManager& names) { return buildScene(scene, names); }, -1.0);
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

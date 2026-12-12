#pragma once
// Runs an OpenSPH scenario on a background thread and publishes particle
// snapshots that the UI thread can pick up for rendering.

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "Scene.h"

namespace Studio {

enum class Field { Speed = 0, Density, Damage, Energy, Body, Count };

const char* fieldName(Field f);

/// One frame of particle data, converted to plain floats for the GPU.
struct Snapshot {
    std::vector<float> pos;     ///< x, y, z, radius per particle (radius = smoothing length)
    std::vector<float> fields[int(Field::Count)];
    bool hasField[int(Field::Count)] = {};
    double time = 0.0;
    double timestep = 0.0;
    double progress = 0.0;  ///< 0..1 within the current stage
    std::int64_t step = 0;
    std::size_t count() const { return pos.size() / 4; }
};

struct Scenario {
    const char* name;
    const char* description;
    int presetId;          ///< Sph::Presets::Id
    int defaultParticles;
    int maxParticles;
    int style;          ///< default render style: 0 glow, 1 spheres
    float size;         ///< default particle size multiplier
    float brightness;   ///< default brightness
};

const std::vector<Scenario>& scenarios();

enum class RunState { Idle, Preparing, Running, Paused, Finished, Failed };

class Simulation {
public:
    ~Simulation();

    /// Builds the scenario's node tree and starts it on a worker thread.
    void start(int scenarioIndex, int particleCount, double durationOverride /* <= 0: preset default */);
    /// Builds a run from bodies placed in the sandbox editor.
    void startScene(const Scene& scene);
    void pause(bool paused);
    void stop();

    RunState state() const { return state_.load(); }
    std::string stage() const;
    std::string error() const;
    double wallclock() const;
    int stageIndex() const { return stageIndex_.load(); }  ///< increments when a new stage starts

    /// If a newer snapshot exists, swaps it into `out` and returns true.
    bool fetch(Snapshot& out, std::uint64_t& lastSeen);

    // Called from the worker thread (via the OpenSPH callbacks).
    void publish(Snapshot&& snap);
    void setStage(const std::string& s);
    void nextStage(const std::string& s);
    bool waitWhilePaused();  ///< returns true if the run should abort
    bool aborting() const { return abort_.load(); }

private:
    void join();
    void reset();
    /// Runs `build()` on the worker thread, then runs the node it returns.
    template <typename Build>
    void launch(Build build, double durationOverride);

    std::thread worker_;
    std::atomic<RunState> state_{ RunState::Idle };
    std::atomic<bool> abort_{ false };
    std::atomic<bool> paused_{ false };
    std::atomic<int> stageIndex_{ 0 };
    std::mutex pauseMutex_;
    std::condition_variable pauseCv_;

    mutable std::mutex dataMutex_;
    Snapshot latest_;
    std::uint64_t version_ = 0;
    std::string stage_;
    std::string error_;
    double startWall_ = 0.0;
};

} // namespace Studio

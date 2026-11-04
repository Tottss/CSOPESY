#pragma once
#include <atomic>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "Config.h"
#include "Process.h"

namespace csopesy {

// Tick-driven CPU scheduler (FCFS or Round Robin). One scheduler thread advances the
// global CPU cycle counter and steps every core once per cycle.
class Scheduler {
public:
    explicit Scheduler(const Config& cfg);
    ~Scheduler();

    void start();
    void stop();

    void startGenerating();   // "scheduler-start"
    void stopGenerating();    // "scheduler-stop"
    bool isGenerating() const { return generating_; }

    // "screen -s": returns nullptr if the name is already taken.
    std::shared_ptr<Process> createProcess(const std::string& name);
    // "screen -r": returns nullptr if not found or already finished.
    std::shared_ptr<Process> findActive(const std::string& name);

    std::string processInfo(const std::shared_ptr<Process>& p);  // "process-smi"
    std::string utilizationReport();                              // "screen -ls" / "report-util"

    const Config& config() const { return cfg_; }

private:
    struct Core { std::shared_ptr<Process> proc; };

    void loop();
    void tick();
    void stepCore(int idx);
    std::shared_ptr<Process> createLocked(const std::string& name);
    std::string nextAutoName();

    Config cfg_;
    std::mutex mtx_;
    std::thread thread_;
    std::atomic<bool> running_{false};
    std::atomic<bool> generating_{false};

    std::uint64_t cycles_ = 0;
    int nextId_ = 1;
    int autoCounter_ = 1;
    std::mt19937 rng_{std::random_device{}()};

    std::vector<Core> cores_;
    std::deque<std::shared_ptr<Process>> ready_;
    std::vector<std::shared_ptr<Process>> sleeping_;
    std::vector<std::shared_ptr<Process>> finished_;
    std::map<std::string, std::shared_ptr<Process>> byName_;
};

}

#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "Config.h"
#include "MemoryManager.h"
#include "Process.h"

namespace csopesy {

enum class ScreenLookupStatus { Active, Violated, NotFound };

struct ScreenLookupResult {
    ScreenLookupStatus       status = ScreenLookupStatus::NotFound;
    std::shared_ptr<Process> proc;
};

// Tick-driven CPU scheduler (FCFS or Round Robin) integrated with demand-paged memory.
class Scheduler {
public:
    explicit Scheduler(const Config& cfg);
    ~Scheduler();

    void start();
    void stop();

    void startGenerating();   // "scheduler-start" / "scheduler-test"
    void stopGenerating();    // "scheduler-stop"
    bool isGenerating() const { return generating_; }

    // "screen -s" / "screen -c": returns nullptr if the name is already taken.
    std::shared_ptr<Process> createProcess(const std::string& name, std::size_t memSize);
    std::shared_ptr<Process> createCustomProcess(const std::string& name,
                                                 std::size_t memSize,
                                                 std::vector<Instruction> code);

    // "screen -r": distinguishes Active, Violated (access violation), and NotFound/Finished.
    ScreenLookupResult lookupScreen(const std::string& name);

    std::string processInfo(const std::shared_ptr<Process>& p);  // in-screen "process-smi"
    std::string processSmiReport();                              // main-menu "process-smi"
    std::string vmstatReport();                                  // main-menu "vmstat"
    std::string utilizationReport();                             // "screen -ls" / "report-util"

    const Config& config() const { return cfg_; }

private:
    struct Core { std::shared_ptr<Process> proc; };

    void loop();
    void tick();
    void stepCore(int idx);
    std::shared_ptr<Process> registerAndEnqueueLocked(const std::string& name,
                                                      std::size_t memSize,
                                                      std::vector<Instruction> code);
    std::shared_ptr<Process> createLocked(const std::string& name);
    std::string nextAutoName();

    Config cfg_;
    MemoryManager mem_;
    std::mutex mtx_;
    std::thread thread_;
    std::atomic<bool> running_{false};
    std::atomic<bool> generating_{false};

    std::uint64_t cycles_ = 0;
    std::uint64_t activeCpuTicks_ = 0;
    std::uint64_t idleCpuTicks_ = 0;
    int nextId_ = 1;
    int autoCounter_ = 1;
    std::mt19937 rng_{std::random_device{}()};

    std::vector<Core> cores_;
    std::deque<std::shared_ptr<Process>> ready_;
    std::vector<std::shared_ptr<Process>> sleeping_;
    std::vector<std::shared_ptr<Process>> finished_;
    std::map<std::string, std::shared_ptr<Process>> byName_;
};

} // namespace csopesy

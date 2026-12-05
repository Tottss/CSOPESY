#include "Scheduler.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <iomanip>
#include <sstream>

#include "Utils.h"

namespace csopesy {

    namespace {

        unsigned log2Pow2(std::uint64_t v) {
            unsigned p = 0;
            while ((1ULL << p) < v) ++p;
            return p;
        }

    } // namespace

    Scheduler::Scheduler(const Config& cfg)
        : cfg_(cfg),
        mem_(static_cast<std::size_t>(cfg.maxOverallMem),
            static_cast<std::size_t>(cfg.memPerFrame)),
        cores_(cfg.numCpu) {
    }

    Scheduler::~Scheduler() { stop(); }

    void Scheduler::start() {
        if (running_.exchange(true)) return;
        thread_ = std::thread(&Scheduler::loop, this);
    }

    void Scheduler::stop() {
        if (!running_.exchange(false)) return;
        if (thread_.joinable()) thread_.join();
    }

    void Scheduler::startGenerating() { generating_ = true; }
    void Scheduler::stopGenerating() { generating_ = false; }

    void Scheduler::loop() {
        while (running_) {
            {
                std::lock_guard<std::mutex> lk(mtx_);
                tick();
            }
            if (cfg_.tickMs > 0) std::this_thread::sleep_for(std::chrono::milliseconds(cfg_.tickMs));
            else std::this_thread::yield();
        }
    }


    // One CPU cycle

    void Scheduler::tick() {
        ++cycles_;


        if (generating_ && cycles_ % cfg_.batchProcessFreq == 0) createLocked(nextAutoName());


        for (auto it = sleeping_.begin(); it != sleeping_.end();) {
            if ((*it)->wakeCycle <= cycles_) {
                (*it)->state = ProcessState::Ready;
                ready_.push_back(*it);
                it = sleeping_.erase(it);
            }
            else {
                ++it;
            }
        }

        for (int i = 0; i < static_cast<int>(cores_.size()); ++i) {
            Core& c = cores_[i];
            if (c.proc) continue;
            auto it = std::find_if(ready_.begin(), ready_.end(),
                [&](const std::shared_ptr<Process>& q) { return mem_.canRun(q->id); });
            if (it != ready_.end()) {
                c.proc = *it;
                ready_.erase(it);
                c.proc->state = ProcessState::Running;
                c.proc->core = i;
                c.proc->quantumLeft = cfg_.quantumCycles;
            }
        }


        for (int i = 0; i < static_cast<int>(cores_.size()); ++i) {
            if (cores_[i].proc) {
                ++activeCpuTicks_;
                stepCore(i);
            }
            else {
                ++idleCpuTicks_;
            }
        }
    }

    void Scheduler::stepCore(int idx) {
        Core& c = cores_[idx];
        std::shared_ptr<Process> p = c.proc;

        ExecResult res;
        if (p->delayLeft > 0) {
            --p->delayLeft;                      
        }
        else {
            res = p->execute(idx, mem_);
            p->delayLeft = (res.sleepTicks > 0) ? 0 : cfg_.delayPerExec;
        }
        if (p->quantumLeft > 0) --p->quantumLeft;

        if (res.memoryViolation) {
            p->state = ProcessState::Violated;
            p->memoryViolation = true;
            p->violationTime = std::time(nullptr);
            p->violationAddr = res.badAddr;
            p->core = -1;
            mem_.freeProcess(p->id);
            c.proc.reset();
            return;
        }

        if (p->finished()) {
            p->state = ProcessState::Finished;
            p->core = -1;
            mem_.freeProcess(p->id);
            finished_.push_back(p);
            c.proc.reset();
        }
        else if (res.sleepTicks > 0) {
            p->state = ProcessState::Sleeping;
            p->wakeCycle = cycles_ + res.sleepTicks;
            p->core = -1;
            sleeping_.push_back(p);
            c.proc.reset();                       
        }
        else if (cfg_.scheduler == "rr" && p->quantumLeft == 0) {
            p->state = ProcessState::Ready;       
            p->core = -1;
            ready_.push_back(p);
            c.proc.reset();
        }
    }


    // Process creation / lookup

    std::string Scheduler::nextAutoName() {
        for (;;) {
            char buf[32];
            std::snprintf(buf, sizeof buf, "p%02d", autoCounter_++);
            if (!byName_.count(buf)) return buf;
        }
    }

    std::shared_ptr<Process> Scheduler::registerAndEnqueueLocked(const std::string& name,
        std::size_t memSize,
        std::vector<Instruction> code) {
        auto p = std::make_shared<Process>(nextId_++, name, memSize, std::move(code));
        std::weak_ptr<Process> wp = p;
        mem_.registerProcess(p->id, p->name, p->memorySize, [wp]() {
            auto sp = wp.lock();
            return sp ? sp->formatSymbolTable() : std::string();
            });
        byName_[name] = p;
        ready_.push_back(p);
        return p;
    }

    std::shared_ptr<Process> Scheduler::createLocked(const std::string& name) {
        std::uniform_int_distribution<std::uint64_t> insDist(cfg_.minIns, cfg_.maxIns);
        std::uniform_int_distribution<unsigned> memExpDist(
            log2Pow2(cfg_.minMemPerProc), log2Pow2(cfg_.maxMemPerProc));
        const std::size_t memSize = static_cast<std::size_t>(1ULL << memExpDist(rng_));
        auto code = generateProgram(static_cast<std::size_t>(insDist(rng_)), memSize, rng_);
        return registerAndEnqueueLocked(name, memSize, std::move(code));
    }

    std::shared_ptr<Process> Scheduler::createProcess(const std::string& name, std::size_t memSize) {
        std::lock_guard<std::mutex> lk(mtx_);
        if (byName_.count(name)) return nullptr;
        std::uniform_int_distribution<std::uint64_t> insDist(cfg_.minIns, cfg_.maxIns);
        auto code = generateProgram(static_cast<std::size_t>(insDist(rng_)), memSize, rng_);
        return registerAndEnqueueLocked(name, memSize, std::move(code));
    }

    std::shared_ptr<Process> Scheduler::createCustomProcess(const std::string& name,
        std::size_t memSize,
        std::vector<Instruction> code) {
        std::lock_guard<std::mutex> lk(mtx_);
        if (byName_.count(name)) return nullptr;
        return registerAndEnqueueLocked(name, memSize, std::move(code));
    }

    ScreenLookupResult Scheduler::lookupScreen(const std::string& name) {
        std::lock_guard<std::mutex> lk(mtx_);
        auto it = byName_.find(name);
        if (it == byName_.end() || it->second->state == ProcessState::Finished) {
            return { ScreenLookupStatus::NotFound, nullptr };
        }
        if (it->second->state == ProcessState::Violated) {
            return { ScreenLookupStatus::Violated, it->second };
        }
        return { ScreenLookupStatus::Active, it->second };
    }


    // Reports

    std::string Scheduler::processInfo(const std::shared_ptr<Process>& p) {
        std::lock_guard<std::mutex> lk(mtx_);
        std::ostringstream o;
        o << "Process name: " << p->name << "\n";
        o << "ID: " << p->id << "\n";
        o << "Logs:\n";
        for (const auto& l : p->logs) {
            o << "(" << formatTime(l.time) << ") Core:" << l.core << " \"" << l.message << "\"\n";
        }
        o << "\n";
        if (p->state == ProcessState::Finished) {
            o << "Finished!\n";
        }
        else if (p->state == ProcessState::Violated) {
            o << p->violationMessage() << "\n";
        }
        else {
            o << "Current instruction line: " << p->pc << "\n";
            o << "Lines of code: " << p->code.size() << "\n";
        }
        return o.str();
    }

    std::string Scheduler::processSmiReport() {
        std::lock_guard<std::mutex> lk(mtx_);
        int usedCores = 0;
        for (const auto& c : cores_) {
            if (c.proc) ++usedCores;
        }
        const int totalCores = static_cast<int>(cores_.size());
        const int cpuUtil = (totalCores > 0) ? (usedCores * 100 / totalCores) : 0;

        const std::size_t totalMem = mem_.totalMemoryBytes();
        const std::size_t usedMem = mem_.usedMemoryBytes();
        const std::size_t memUtil = (totalMem > 0) ? (usedMem * 100 / totalMem) : 0;

        const auto resident = mem_.residentProcessMemory();

        std::ostringstream o;
        o << "--------------------------------------------\n"
            << "| PROCESS-SMI V01.00 Driver Version: 01.00 |\n"
            << "--------------------------------------------\n"
            << "CPU-Util: " << cpuUtil << "%\n"
            << "Memory Usage: " << usedMem << "B / " << totalMem << "B\n"
            << "Memory Util: " << memUtil << "%\n\n"
            << "============================================\n"
            << "Running processes and memory usage:\n"
            << "--------------------------------------------\n";
        for (const auto& entry : resident) {
            o << std::left << std::setw(14) << entry.name << entry.bytes << "B\n";
        }
        o << "--------------------------------------------\n";
        return o.str();
    }

    std::string Scheduler::vmstatReport() {
        std::lock_guard<std::mutex> lk(mtx_);
        const std::size_t totalMem = mem_.totalMemoryBytes();
        const std::size_t usedMem = mem_.usedMemoryBytes();
        const std::size_t freeMem = mem_.freeMemoryBytes();
        const std::uint64_t totalTicks = activeCpuTicks_ + idleCpuTicks_;

        std::ostringstream o;
        o << std::setw(12) << totalMem << " total memory\n"
            << std::setw(12) << usedMem << " used memory\n"
            << std::setw(12) << freeMem << " free memory\n"
            << std::setw(12) << idleCpuTicks_ << " idle cpu ticks\n"
            << std::setw(12) << activeCpuTicks_ << " active cpu ticks\n"
            << std::setw(12) << totalTicks << " total cpu ticks\n"
            << std::setw(12) << mem_.pagesPagedIn() << " num paged in\n"
            << std::setw(12) << mem_.pagesPagedOut() << " num paged out\n";
        return o.str();
    }

    std::string Scheduler::utilizationReport() {
        std::lock_guard<std::mutex> lk(mtx_);
        int used = 0;
        for (auto& c : cores_) if (c.proc) ++used;
        int total = static_cast<int>(cores_.size());

        std::ostringstream o;
        o << "CPU utilization: " << (used * 100 / total) << "%\n";
        o << "Cores used: " << used << "\n";
        o << "Cores available: " << (total - used) << "\n";
        o << "Queued (ready/sleeping): " << (ready_.size() + sleeping_.size()) << "\n\n";
        o << "--------------------------------------\n";
        o << "Running processes:\n";
        for (int i = 0; i < total; ++i) {
            auto& p = cores_[i].proc;
            if (!p) continue;
            o << std::left << std::setw(12) << p->name << " (" << formatTime(p->createdAt) << ")   "
                << "Core: " << std::setw(4) << i << " " << p->pc << " / " << p->code.size() << "\n";
        }
        o << "\nFinished processes:\n";
        for (auto& p : finished_) {
            o << std::left << std::setw(12) << p->name << " (" << formatTime(p->createdAt) << ")   "
                << std::setw(10) << "Finished" << " " << p->code.size() << " / " << p->code.size() << "\n";
        }
        o << "--------------------------------------\n";
        return o.str();
    }

} // namespace csopesy
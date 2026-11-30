#include "Scheduler.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <iomanip>
#include <sstream>

#include "Utils.h"

namespace csopesy {

Scheduler::Scheduler(const Config& cfg) : cfg_(cfg), cores_(cfg.numCpu) {}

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

    //  batch process generation ("scheduler-start")
    if (generating_ && cycles_ % cfg_.batchProcessFreq == 0) createLocked(nextAutoName());

    //  wake sleeping processes
    for (auto it = sleeping_.begin(); it != sleeping_.end();) {
        if ((*it)->wakeCycle <= cycles_) {
            (*it)->state = ProcessState::Ready;
            ready_.push_back(*it);
            it = sleeping_.erase(it);
        } else ++it;
    }

    // dispatch ready processes to idle cores before stepping any core so a
    // process preempted on an earlier core cannot run twice in the same cycle
    for (int i = 0; i < static_cast<int>(cores_.size()); ++i) {
        Core& c = cores_[i];
        if (!c.proc && !ready_.empty()) {
            c.proc = ready_.front();
            ready_.pop_front();
            c.proc->state = ProcessState::Running;
            c.proc->core = i;
            c.proc->quantumLeft = cfg_.quantumCycles;
        }
    }

    // execute one cycle on every busy core
    for (int i = 0; i < static_cast<int>(cores_.size()); ++i) {
        if (cores_[i].proc) stepCore(i);
    }
}

void Scheduler::stepCore(int idx) {
    Core& c = cores_[idx];
    std::shared_ptr<Process> p = c.proc;

    std::uint16_t sleepTicks = 0;
    if (p->delayLeft > 0) {
        --p->delayLeft;                       // busy-waiting: still occupies the core
    } else {
        sleepTicks = p->execute(idx);
        p->delayLeft = (sleepTicks > 0) ? 0 : cfg_.delayPerExec;
    }
    if (p->quantumLeft > 0) --p->quantumLeft;

    if (p->finished()) {
        p->state = ProcessState::Finished;
        p->core = -1;
        finished_.push_back(p);
        c.proc.reset();
    } else if (sleepTicks > 0) {
        p->state = ProcessState::Sleeping;
        p->wakeCycle = cycles_ + sleepTicks;
        p->core = -1;
        sleeping_.push_back(p);
        c.proc.reset();                       // SLEEP relinquishes the CPU
    } else if (cfg_.scheduler == "rr" && p->quantumLeft == 0) {
        p->state = ProcessState::Ready;       // time slice over: back of the queue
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

std::shared_ptr<Process> Scheduler::createLocked(const std::string& name) {
    std::uniform_int_distribution<std::uint64_t> dist(cfg_.minIns, cfg_.maxIns);
    auto p = std::make_shared<Process>(nextId_++, name,
                                       generateProgram(static_cast<std::size_t>(dist(rng_)), rng_));
    byName_[name] = p;
    ready_.push_back(p);
    return p;
}

std::shared_ptr<Process> Scheduler::createProcess(const std::string& name) {
    std::lock_guard<std::mutex> lk(mtx_);
    if (byName_.count(name)) return nullptr;
    return createLocked(name);
}

std::shared_ptr<Process> Scheduler::findActive(const std::string& name) {
    std::lock_guard<std::mutex> lk(mtx_);
    auto it = byName_.find(name);
    if (it == byName_.end() || it->second->state == ProcessState::Finished) return nullptr;
    return it->second;
}


// Reports

std::string Scheduler::processInfo(const std::shared_ptr<Process>& p) {
    std::lock_guard<std::mutex> lk(mtx_);
    std::ostringstream o;
    o << "Process name: " << p->name << "\n";
    o << "ID: " << p->id << "\n";
    o << "Logs:\n";
    for (const auto& l : p->logs)
        o << "(" << formatTime(l.time) << ") Core:" << l.core << " \"" << l.message << "\"\n";
    o << "\n";
    if (p->state == ProcessState::Finished) {
        o << "Finished!\n";
    } else {
        o << "Current instruction line: " << p->pc << "\n";
        o << "Lines of code: " << p->code.size() << "\n";
    }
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

} 
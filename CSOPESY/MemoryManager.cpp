#include "MemoryManager.h"

#include <algorithm>
#include <fstream>
#include <iomanip>

namespace csopesy {

MemoryManager::MemoryManager(std::size_t maxOverallMem,
                             std::size_t memPerFrame,
                             std::string backingStorePath)
    : maxOverallMem_(maxOverallMem),
      memPerFrame_(std::max<std::size_t>(1, memPerFrame)),
      backingStorePath_(std::move(backingStorePath)) {
    const std::size_t numFrames = std::max<std::size_t>(1, maxOverallMem_ / memPerFrame_);
    frames_.resize(numFrames);
    for (auto& f : frames_) {
        f.data.assign(memPerFrame_, 0);
    }
    flushBackingStore();
}

void MemoryManager::registerProcess(int pid,
                                    std::string name,
                                    std::size_t memSize,
                                    std::function<std::string()> symbolSnapshotFn) {
    const std::size_t numPages = std::max<std::size_t>(1, (memSize + memPerFrame_ - 1) / memPerFrame_);
    ProcessMemInfo info;
    info.name = std::move(name);
    info.memSize = memSize;
    info.pages.resize(numPages);
    info.symbolSnapshotFn = std::move(symbolSnapshotFn);
    procs_[pid] = std::move(info);
}

int MemoryManager::ensurePageLoaded(int pid, std::size_t pageNo) {
    auto procIt = procs_.find(pid);
    if (procIt == procs_.end() || pageNo >= procIt->second.pages.size()) return -1;

    ProcessMemInfo& proc = procIt->second;
    PageTableEntry& entry = proc.pages[pageNo];

    if (entry.valid) {
        frames_[entry.frameIndex].lastUsedSeq = ++accessSeq_;
        return entry.frameIndex;
    }

    int targetFrame = -1;
    for (int i = 0; i < static_cast<int>(frames_.size()); ++i) {
        if (!frames_[i].occupied) {
            targetFrame = i;
            break;
        }
    }

    bool backingDirty = false;
    if (targetFrame < 0) {
        // LRU eviction: select frame with smallest lastUsedSeq.
        targetFrame = 0;
        for (int i = 1; i < static_cast<int>(frames_.size()); ++i) {
            if (frames_[i].lastUsedSeq < frames_[targetFrame].lastUsedSeq) {
                targetFrame = i;
            }
        }

        Frame& victim = frames_[targetFrame];
        BackingPage bp;
        bp.processName = victim.processName;
        bp.data = victim.data;

        auto vIt = procs_.find(victim.pid);
        if (vIt != procs_.end()) {
            if (victim.pageNumber == 0 && vIt->second.symbolSnapshotFn) {
                bp.symbols = vIt->second.symbolSnapshotFn();
            }
            if (victim.pageNumber < vIt->second.pages.size()) {
                PageTableEntry& vPte = vIt->second.pages[victim.pageNumber];
                vPte.valid = false;
                vPte.frameIndex = -1;
                vPte.inBackingStore = true;
            }
        }

        backingStore_[{victim.pid, victim.pageNumber}] = std::move(bp);
        ++pagesPagedOut_;
        backingDirty = true;
    }

    Frame& dst = frames_[targetFrame];
    if (entry.inBackingStore) {
        auto bsIt = backingStore_.find({pid, pageNo});
        if (bsIt != backingStore_.end()) {
            dst.data = std::move(bsIt->second.data);
            if (dst.data.size() != memPerFrame_) dst.data.assign(memPerFrame_, 0);
            backingStore_.erase(bsIt);
            backingDirty = true;
        } else {
            std::fill(dst.data.begin(), dst.data.end(), 0);
        }
        entry.inBackingStore = false;
    } else {
        std::fill(dst.data.begin(), dst.data.end(), 0);
    }

    dst.occupied = true;
    dst.pid = pid;
    dst.processName = proc.name;
    dst.pageNumber = pageNo;
    dst.lastUsedSeq = ++accessSeq_;

    entry.valid = true;
    entry.frameIndex = targetFrame;
    ++pagesPagedIn_;

    if (backingDirty) flushBackingStore();
    return targetFrame;
}

void MemoryManager::touchSymbolTable(int pid) {
    ensurePageLoaded(pid, 0);
}

bool MemoryManager::checkBounds(int pid, std::uint32_t addr) const {
    auto it = procs_.find(pid);
    if (it == procs_.end()) return false;
    return addr < it->second.memSize && (it->second.memSize - addr) >= 2;
}

bool MemoryManager::canRun(int pid) const {
    auto it = procs_.find(pid);
    return it != procs_.end() && it->second.pages.size() <= frames_.size();
}

bool MemoryManager::readUint16(int pid, std::uint32_t addr, std::uint16_t& out) {
    if (!checkBounds(pid, addr)) return false;

    const std::size_t p0 = addr / memPerFrame_;
    const std::size_t o0 = addr % memPerFrame_;
    const int f0 = ensurePageLoaded(pid, p0);
    if (f0 < 0) return false;
    const std::uint8_t lo = frames_[f0].data[o0];

    const std::uint32_t addr1 = addr + 1;
    const std::size_t p1 = addr1 / memPerFrame_;
    const std::size_t o1 = addr1 % memPerFrame_;
    const int f1 = ensurePageLoaded(pid, p1);
    if (f1 < 0) return false;
    const std::uint8_t hi = frames_[f1].data[o1];

    out = static_cast<std::uint16_t>(lo | (static_cast<std::uint16_t>(hi) << 8));
    return true;
}

bool MemoryManager::writeUint16(int pid, std::uint32_t addr, std::uint16_t val) {
    if (!checkBounds(pid, addr)) return false;

    const std::uint8_t lo = static_cast<std::uint8_t>(val & 0xFFu);
    const std::uint8_t hi = static_cast<std::uint8_t>((val >> 8) & 0xFFu);

    const std::size_t p0 = addr / memPerFrame_;
    const std::size_t o0 = addr % memPerFrame_;
    const int f0 = ensurePageLoaded(pid, p0);
    if (f0 < 0) return false;
    frames_[f0].data[o0] = lo;

    const std::uint32_t addr1 = addr + 1;
    const std::size_t p1 = addr1 / memPerFrame_;
    const std::size_t o1 = addr1 % memPerFrame_;
    const int f1 = ensurePageLoaded(pid, p1);
    if (f1 < 0) return false;
    frames_[f1].data[o1] = hi;

    return true;
}

void MemoryManager::freeProcess(int pid) {
    for (auto& f : frames_) {
        if (f.occupied && f.pid == pid) {
            f.occupied = false;
            f.pid = -1;
            f.processName.clear();
            f.pageNumber = 0;
            f.lastUsedSeq = 0;
            std::fill(f.data.begin(), f.data.end(), 0);
        }
    }

    bool erasedBacking = false;
    for (auto it = backingStore_.lower_bound({pid, 0});
         it != backingStore_.end() && it->first.first == pid;) {
        it = backingStore_.erase(it);
        erasedBacking = true;
    }

    procs_.erase(pid);
    if (erasedBacking) flushBackingStore();
}

std::size_t MemoryManager::usedMemoryBytes() const {
    std::size_t occupiedCount = 0;
    for (const auto& f : frames_) {
        if (f.occupied) ++occupiedCount;
    }
    return occupiedCount * memPerFrame_;
}

std::vector<ProcessMemUsage> MemoryManager::residentProcessMemory() const {
    std::map<int, ProcessMemUsage> grouped;
    for (const auto& f : frames_) {
        if (!f.occupied) continue;
        auto& entry = grouped[f.pid];
        entry.pid = f.pid;
        entry.name = f.processName;
        entry.bytes += memPerFrame_;
    }

    std::vector<ProcessMemUsage> out;
    out.reserve(grouped.size());
    for (auto& kv : grouped) {
        out.push_back(std::move(kv.second));
    }
    return out;
}

void MemoryManager::flushBackingStore() const {
    std::ofstream out(backingStorePath_, std::ios::trunc);
    if (!out) return;

    out << "# CSOPESY Backing Store (mem-per-frame: " << memPerFrame_ << " bytes)\n";
    for (const auto& kv : backingStore_) {
        const int pid = kv.first.first;
        const std::size_t pageNo = kv.first.second;
        const BackingPage& bp = kv.second;

        out << "PID=" << pid
            << " NAME=" << bp.processName
            << " PAGE=" << pageNo;
        if (!bp.symbols.empty()) {
            out << " SYMBOLS=[" << bp.symbols << "]";
        }
        out << " DATA=";
        for (std::size_t i = 0; i < bp.data.size(); ++i) {
            if (i > 0) out << ' ';
            out << std::hex << std::nouppercase << std::setw(2) << std::setfill('0')
                << static_cast<unsigned>(bp.data[i]);
        }
        out << std::dec << "\n";
    }
}

} // namespace csopesy

#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace csopesy {

struct ProcessMemUsage {
    int         pid = 0;
    std::string name;
    std::size_t bytes = 0;
};

// Demand-paging physical memory manager with LRU replacement and backing store persistence.
class MemoryManager {
public:
    MemoryManager(std::size_t maxOverallMem,
                  std::size_t memPerFrame,
                  std::string backingStorePath = "csopesy-backing-store.txt");

    void registerProcess(int pid,
                         std::string name,
                         std::size_t memSize,
                         std::function<std::string()> symbolSnapshotFn);
    // False when the process has more pages than there are physical frames.
    bool canRun(int pid) const;

    // Ensures Page 0 (symbol table segment) is resident in physical memory.
    void touchSymbolTable(int pid);

    // Reads/writes a uint16_t at virtual address `addr`. Returns false on access violation.
    bool readUint16(int pid, std::uint32_t addr, std::uint16_t& out);
    bool writeUint16(int pid, std::uint32_t addr, std::uint16_t val);

    // Releases all resident frames and backing store entries owned by `pid`.
    void freeProcess(int pid);

    std::size_t   totalMemoryBytes() const { return maxOverallMem_; }
    std::size_t   memPerFrameBytes() const { return memPerFrame_; }
    std::size_t   usedMemoryBytes() const;
    std::size_t   freeMemoryBytes() const { return totalMemoryBytes() - usedMemoryBytes(); }
    std::uint64_t pagesPagedIn() const { return pagesPagedIn_; }
    std::uint64_t pagesPagedOut() const { return pagesPagedOut_; }

    std::vector<ProcessMemUsage> residentProcessMemory() const;

private:
    struct Frame {
        bool                      occupied = false;
        int                       pid = -1;
        std::string               processName;
        std::size_t               pageNumber = 0;
        std::uint64_t             lastUsedSeq = 0;
        std::vector<std::uint8_t> data;
    };

    struct PageTableEntry {
        bool valid = false;
        int  frameIndex = -1;
        bool inBackingStore = false;
    };

    struct ProcessMemInfo {
        std::string                  name;
        std::size_t                  memSize = 0;
        std::vector<PageTableEntry>  pages;
        std::function<std::string()> symbolSnapshotFn;
    };

    struct BackingPage {
        std::string               processName;
        std::vector<std::uint8_t> data;
        std::string               symbols;
    };

    int  ensurePageLoaded(int pid, std::size_t pageNo);
    bool checkBounds(int pid, std::uint32_t addr) const;
    void flushBackingStore() const;

    std::size_t   maxOverallMem_ = 0;
    std::size_t   memPerFrame_ = 64;
    std::string   backingStorePath_;
    std::uint64_t accessSeq_ = 0;
    std::uint64_t pagesPagedIn_ = 0;
    std::uint64_t pagesPagedOut_ = 0;

    std::vector<Frame>                                  frames_;
    std::unordered_map<int, ProcessMemInfo>             procs_;
    std::map<std::pair<int, std::size_t>, BackingPage>  backingStore_;
};

} // namespace csopesy

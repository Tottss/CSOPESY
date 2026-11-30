#pragma once
#include <cstdint>
#include <string>

namespace csopesy {

struct Config {
    std::uint32_t numCpu = 4;            // [1, 128]
    std::string   scheduler = "rr";      // "fcfs" | "rr"
    std::uint64_t quantumCycles = 5;     // [1, 2^32]
    std::uint64_t batchProcessFreq = 1;  // [1, 2^32]
    std::uint64_t minIns = 1000;         // [1, 2^32]
    std::uint64_t maxIns = 2000;         // [1, 2^32]
    std::uint64_t delayPerExec = 0;      // [0, 2^32]
    std::uint64_t maxOverallMem = 16384; // [64, 65536], power of 2
    std::uint64_t memPerFrame = 64;      // [64, 65536], power of 2
    std::uint64_t minMemPerProc = 256;   // [64, 65536], power of 2
    std::uint64_t maxMemPerProc = 512;   // [64, 65536], power of 2
    std::uint32_t tickMs = 5;            

    // Reads a space-separated config file. Returns false and fills `error` on failure.
    static bool load(const std::string& path, Config& out, std::string& error);
};

}

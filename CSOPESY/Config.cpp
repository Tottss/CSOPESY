#include "Config.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <set>
#include <sstream>

#include "Utils.h"

namespace csopesy {

namespace {

constexpr std::uint64_t MAX32 = 4294967296ULL;
constexpr std::uint64_t MIN_MEM = 64ULL;
constexpr std::uint64_t MAX_MEM = 65536ULL;

bool parseUInt(const std::string& s, std::uint64_t& out) {
    if (s.empty() || !std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isdigit(c); }))
        return false;
    try { out = std::stoull(s); } catch (...) { return false; }
    return true;
}

std::string stripQuotes(std::string s) {
    if (s.size() >= 2 && (s.front() == '"' || s.front() == '\'') && s.back() == s.front())
        s = s.substr(1, s.size() - 2);
    return s;
}

} 

bool Config::load(const std::string& path, Config& out, std::string& error) {
    std::ifstream in(path);
    if (!in) { error = "Could not open '" + path + "'."; return false; }

    Config c;
    std::set<std::string> seen;
    std::string line;
    int lineNo = 0;

    auto numeric = [&](const std::string& key, const std::string& val, std::uint64_t lo,
                       std::uint64_t hi, std::uint64_t& dst) {
        std::uint64_t v;
        if (!parseUInt(val, v) || v < lo || v > hi) {
            error = "Line " + std::to_string(lineNo) + ": '" + key + "' must be an integer in [" +
                    std::to_string(lo) + ", " + std::to_string(hi) + "].";
            return false;
        }
        dst = v;
        return true;
    };

    auto memParam = [&](const std::string& key, const std::string& val, std::uint64_t& dst) {
        std::uint64_t v;
        if (!parseUInt(val, v) || !isPowerOfTwoInRange(v, MIN_MEM, MAX_MEM)) {
            error = "Line " + std::to_string(lineNo) + ": '" + key +
                    "' must be a power of 2 in [64, 65536].";
            return false;
        }
        dst = v;
        return true;
    };

    while (std::getline(in, line)) {
        ++lineNo;
        std::istringstream ss(line);
        std::string key, val;
        if (!(ss >> key)) continue;           
        if (key[0] == '#') continue;          
        if (!(ss >> val)) { error = "Line " + std::to_string(lineNo) + ": missing value for '" + key + "'."; return false; }
        val = stripQuotes(val);
        seen.insert(key);

        std::uint64_t v = 0;
        if (key == "num-cpu") {
            if (!numeric(key, val, 1, 128, v)) return false;
            c.numCpu = static_cast<std::uint32_t>(v);
        } else if (key == "scheduler") {
            std::transform(val.begin(), val.end(), val.begin(), [](unsigned char ch) { return std::tolower(ch); });
            if (val != "fcfs" && val != "rr") {
                error = "Line " + std::to_string(lineNo) + ": 'scheduler' must be \"fcfs\" or \"rr\".";
                return false;
            }
            c.scheduler = val;
        } else if (key == "quantum-cycles") {
            if (!numeric(key, val, 1, MAX32, c.quantumCycles)) return false;
        } else if (key == "batch-process-freq") {
            if (!numeric(key, val, 1, MAX32, c.batchProcessFreq)) return false;
        } else if (key == "min-ins") {
            if (!numeric(key, val, 1, MAX32, c.minIns)) return false;
        } else if (key == "max-ins") {
            if (!numeric(key, val, 1, MAX32, c.maxIns)) return false;
        } else if (key == "delay-per-exec" || key == "delays-per-exec") { 
            if (!numeric(key, val, 0, MAX32, c.delayPerExec)) return false;
            seen.insert("delay-per-exec");
        } else if (key == "max-overall-mem") {
            if (!memParam(key, val, c.maxOverallMem)) return false;
        } else if (key == "mem-per-frame") {
            if (!memParam(key, val, c.memPerFrame)) return false;
        } else if (key == "min-mem-per-proc") {
            if (!memParam(key, val, c.minMemPerProc)) return false;
        } else if (key == "max-mem-per-proc") {
            if (!memParam(key, val, c.maxMemPerProc)) return false;
        } else if (key == "tick-ms") {
            if (!numeric(key, val, 0, 10000, v)) return false;
            c.tickMs = static_cast<std::uint32_t>(v);
        } else {
            error = "Line " + std::to_string(lineNo) + ": unknown parameter '" + key + "'.";
            return false;
        }
    }

    for (const char* req : {"num-cpu", "scheduler", "quantum-cycles", "batch-process-freq",
                            "min-ins", "max-ins", "delay-per-exec", "max-overall-mem",
                            "mem-per-frame", "min-mem-per-proc", "max-mem-per-proc"}) {
        if (!seen.count(req)) { error = std::string("Missing parameter '") + req + "'."; return false; }
    }
    if (c.minIns > c.maxIns) { error = "'min-ins' must be <= 'max-ins'."; return false; }
    if (c.minMemPerProc > c.maxMemPerProc) {
        error = "'min-mem-per-proc' must be <= 'max-mem-per-proc'.";
        return false;
    }
    if (c.memPerFrame > c.maxOverallMem) {
        error = "'mem-per-frame' must be <= 'max-overall-mem'.";
        return false;
    }

    out = c;
    return true;
}

} 

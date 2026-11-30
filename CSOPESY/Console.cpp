#include "Console.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>

#include "Utils.h"

namespace csopesy {

namespace {

const char* PROMPT = "root:\\> ";
constexpr std::uint64_t MIN_PROC_MEM = 64ULL;
constexpr std::uint64_t MAX_PROC_MEM = 65536ULL;

std::vector<std::string> tokenize(const std::string& line) {
    std::vector<std::string> t;
    std::string cur;
    bool inQuotes = false;
    bool inToken = false;

    for (std::size_t i = 0; i < line.size(); ++i) {
        char ch = line[i];
        if (inQuotes) {
            if (ch == '\\' && i + 1 < line.size() && (line[i + 1] == '"' || line[i + 1] == '\\')) {
                cur.push_back(line[++i]);
            } else if (ch == '"') {
                inQuotes = false;
            } else {
                cur.push_back(ch);
            }
        } else if (ch == '"') {
            inQuotes = true;
            inToken = true;
        } else if (std::isspace(static_cast<unsigned char>(ch))) {
            if (inToken) {
                t.push_back(std::move(cur));
                cur.clear();
                inToken = false;
            }
        } else {
            cur.push_back(ch);
            inToken = true;
        }
    }
    if (inToken) t.push_back(std::move(cur));
    return t;
}

bool parseValidProcMem(const std::string& s, std::size_t& out) {
    if (s.empty() || !std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isdigit(c); })) {
        return false;
    }
    std::uint64_t v = 0;
    try {
        v = std::stoull(s);
    } catch (...) {
        return false;
    }
    if (!isPowerOfTwoInRange(v, MIN_PROC_MEM, MAX_PROC_MEM)) return false;
    out = static_cast<std::size_t>(v);
    return true;
}

} // namespace

void Console::printBanner() const {
    std::cout << R"(   ____  ____   ___  ____  _____ ____  __   __)" << "\n"
              << R"(  / ___|/ ___| / _ \|  _ \| ____/ ___| \ \ / /)" << "\n"
              << R"( | |    \___ \| | | | |_) |  _| \___ \  \ V / )" << "\n"
              << R"( | |___  ___) | |_| |  __/| |___ ___) |  | |  )" << "\n"
              << R"(  \____||____/ \___/|_|   |_____|____/   |_|  )" << "\n"
              << "----------------------------------------------\n"
              << "Welcome to CSOPESY Emulator!\n\n"
              << "Developers:\n"
              << "Jeruel I. Fabricante\n\n"
              << "Anousheh Monick R. Galvez\n\n"
              << "Saoud A. Abdulrahman\n\n"
              << "Last updated: 09-18-2026\n"
              << "----------------------------------------------\n"
              << "Commands: initialize, screen -s <name> <mem>, screen -c <name> <mem> \"<ins>\",\n"
              << "          screen -r <name>, screen -ls, process-smi, vmstat,\n"
              << "          scheduler-start, scheduler-stop, report-util, clear, exit\n\n";
}

int Console::run() {
    printBanner();
    std::string line;
    for (;;) {
        std::cout << PROMPT << std::flush;
        if (!std::getline(std::cin, line)) break;
        auto t = tokenize(line);
        if (t.empty()) continue;
        const std::string& cmd = t[0];

        if (cmd == "exit") break;

        if (!initialized_) {
            if (cmd == "initialize") doInitialize();
            else std::cout << "Please run 'initialize' first.\n";
            continue;
        }

        if (cmd == "initialize") {
            std::cout << "Already initialized.\n";
        } else if (cmd == "clear") {
            clearScreen();
            printBanner();
        } else if (cmd == "screen") {
            handleScreen(t);
        } else if (cmd == "process-smi") {
            std::cout << sched_->processSmiReport();
        } else if (cmd == "vmstat") {
            std::cout << sched_->vmstatReport();
        } else if (cmd == "scheduler-start" || cmd == "scheduler-test") {
            if (sched_->isGenerating()) std::cout << "Scheduler is already generating processes.\n";
            else { sched_->startGenerating(); std::cout << "Generating dummy processes...\n"; }
        } else if (cmd == "scheduler-stop") {
            if (!sched_->isGenerating()) std::cout << "Scheduler is not generating processes.\n";
            else { sched_->stopGenerating(); std::cout << "Stopped generating dummy processes.\n"; }
        } else if (cmd == "report-util") {
            doReportUtil();
        } else {
            std::cout << "Unknown command: " << cmd << "\n";
        }
    }
    if (sched_) sched_->stop();
    return 0;
}

void Console::doInitialize() {
    Config c;
    std::string err;
    if (!Config::load("config.txt", c, err)) {
        std::cout << "Initialization failed: " << err << "\n";
        return;
    }
    cfg_ = c;
    sched_ = std::make_unique<Scheduler>(cfg_);
    sched_->start();
    initialized_ = true;
    std::cout << "Initialized: num-cpu=" << cfg_.numCpu << ", scheduler=" << cfg_.scheduler
              << ", quantum-cycles=" << cfg_.quantumCycles
              << ", batch-process-freq=" << cfg_.batchProcessFreq
              << ", min-ins=" << cfg_.minIns << ", max-ins=" << cfg_.maxIns
              << ", delay-per-exec=" << cfg_.delayPerExec
              << ", max-overall-mem=" << cfg_.maxOverallMem
              << ", mem-per-frame=" << cfg_.memPerFrame
              << ", min-mem-per-proc=" << cfg_.minMemPerProc
              << ", max-mem-per-proc=" << cfg_.maxMemPerProc << "\n";
}

void Console::handleScreen(const std::vector<std::string>& a) {
    if (a.size() == 2 && a[1] == "-ls") {
        std::cout << sched_->utilizationReport();
    } else if (a.size() >= 2 && a[1] == "-s") {
        if (a.size() != 4) {
            std::cout << "Usage: screen -s <process_name> <process_memory_size>\n";
            return;
        }
        std::size_t memSize = 0;
        if (!parseValidProcMem(a[3], memSize)) {
            std::cout << "invalid memory allocation\n";
            return;
        }
        auto p = sched_->createProcess(a[2], memSize);
        if (!p) { std::cout << "Process " << a[2] << " already exists.\n"; return; }
        attach(p);
    } else if (a.size() >= 2 && a[1] == "-c") {
        if (a.size() != 5) {
            std::cout << "invalid command\n";
            return;
        }
        std::size_t memSize = 0;
        if (!parseValidProcMem(a[3], memSize)) {
            std::cout << "invalid memory allocation\n";
            return;
        }
        std::vector<Instruction> code;
        std::string err;
        if (!parseUserInstructions(a[4], code, err)) {
            std::cout << "invalid command\n";
            return;
        }
        auto p = sched_->createCustomProcess(a[2], memSize, std::move(code));
        if (!p) { std::cout << "Process " << a[2] << " already exists.\n"; return; }
        attach(p);
    } else if (a.size() == 3 && a[1] == "-r") {
        auto res = sched_->lookupScreen(a[2]);
        if (res.status == ScreenLookupStatus::NotFound) {
            std::cout << "Process " << a[2] << " not found.\n";
            return;
        }
        if (res.status == ScreenLookupStatus::Violated) {
            std::cout << res.proc->violationMessage() << "\n";
            return;
        }
        attach(res.proc);
    } else {
        std::cout << "Usage: screen -s <name> <mem> | screen -c <name> <mem> \"<ins>\" | "
                     "screen -r <name> | screen -ls\n";
    }
}

void Console::attach(const std::shared_ptr<Process>& p) {
    clearScreen();
    std::cout << sched_->processInfo(p) << "\n";
    std::string line;
    for (;;) {
        std::cout << PROMPT << std::flush;
        if (!std::getline(std::cin, line)) return;
        auto t = tokenize(line);
        if (t.empty()) continue;
        if (t[0] == "exit") { clearScreen(); printBanner(); return; }
        if (t[0] == "process-smi") std::cout << "\n" << sched_->processInfo(p) << "\n";
        else std::cout << "Unknown command. Available: process-smi, exit\n";
    }
}

void Console::doReportUtil() {
    const std::string path = "csopesy-log.txt";
    std::ofstream f(path);
    if (!f) { std::cout << "Could not write " << path << "\n"; return; }
    f << sched_->utilizationReport();
    f.close();
    std::cout << "Report generated at " << std::filesystem::absolute(path).string() << "!\n";
}

} // namespace csopesy

#pragma once
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

namespace csopesy {

class MemoryManager;

// 64-byte symbol table segment stores up to 32 uint16_t variables (2 bytes each).
constexpr std::size_t MAX_VARS = 32;

// FOR loops are expanded into a flat instruction list when the process is created,
// so "lines of code" and "current instruction line" are simple counters.
enum class Op : std::uint8_t { Print, Declare, Add, Subtract, Sleep, Read, Write };

struct Operand {
    bool          isVar = false;
    std::string   varName;
    std::uint16_t value = 0;  // literal value when !isVar
};

struct Instruction {
    Op            op = Op::Print;
    std::string   dstVar;
    Operand       a, b;
    std::uint32_t memAddr = 0;
    bool          hasCustomPrint = false;
    std::string   printPrefix;
    std::string   printVar;
};

struct LogEntry {
    std::time_t time;
    int         core;
    std::string message;
};

struct ExecResult {
    std::uint16_t sleepTicks = 0;
    bool          memoryViolation = false;
    std::uint32_t badAddr = 0;
};

enum class ProcessState { Ready, Running, Sleeping, Finished, Violated };

class Process {
public:
    Process(int id, std::string name, std::size_t memSize, std::vector<Instruction> code);

    // Executes the next instruction on `coreId`.
    ExecResult execute(int coreId, MemoryManager& mem);
    bool finished() const { return pc >= code.size(); }

    std::string formatSymbolTable() const;
    std::string violationMessage() const;

    int                      id;
    std::string              name;
    std::time_t              createdAt;
    std::size_t              memorySize = 0;
    std::vector<Instruction> code;
    std::size_t              pc = 0;

    std::unordered_map<std::string, std::uint16_t> vars;
    std::vector<std::string>                       varOrder;
    std::vector<LogEntry>                          logs;

    ProcessState  state = ProcessState::Ready;
    int           core = -1;
    std::uint64_t wakeCycle = 0;
    std::uint64_t delayLeft = 0;
    std::uint64_t quantumLeft = 0;

    bool          memoryViolation = false;
    std::time_t   violationTime = 0;
    std::uint32_t violationAddr = 0;

private:
    void          declareVar(const std::string& varName, std::uint16_t val);
    std::uint16_t readVar(const std::string& varName);
    void          writeVar(const std::string& varName, std::uint16_t val);
    std::uint16_t readOperand(const Operand& o);
};

// Builds a random program of `length` instructions targeting valid addresses within `memorySize`.
// FOR loops are generated randomly and can be nested up to 3 deep.
std::vector<Instruction> generateProgram(std::size_t length, std::size_t memorySize, std::mt19937& rng);

// Parses semicolon-separated user instructions for `screen -c` (1 to 50 top-level statements).
bool parseUserInstructions(const std::string& raw, std::vector<Instruction>& out, std::string& error);

} // namespace csopesy

#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <random>
#include <string>
#include <vector>

namespace csopesy {

constexpr std::size_t  NUM_VARS = 8;
constexpr std::uint8_t NO_VAR = 0xFF;
extern const char* const VAR_NAMES[NUM_VARS];

// FOR loops are expanded into a flat instruction list when the process is generated,
// so "lines of code" and "current instruction line" are simple counters.
enum class Op : std::uint8_t { Print, Declare, Add, Subtract, Sleep };

struct Operand {
    bool          isVar = false;
    std::uint16_t value = 0;  // literal value, or variable index when isVar
};

struct Instruction {
    Op           op = Op::Print;
    std::uint8_t dst = 0;             // target variable (DECLARE/ADD/SUBTRACT)
    std::uint8_t printVar = NO_VAR;   // PRINT: optional variable to append
    Operand      a, b;                // DECLARE: a=value | ADD/SUB: a,b | SLEEP: a=ticks
};

struct LogEntry {
    std::time_t time;
    int         core;
    std::string message;
};

enum class ProcessState { Ready, Running, Sleeping, Finished };

class Process {
public:
    Process(int id, std::string name, std::vector<Instruction> code);

    // Executes the next instruction on `coreId`. Returns SLEEP ticks (0 if none).
    std::uint16_t execute(int coreId);
    bool finished() const { return pc >= code.size(); }

    int                      id;
    std::string              name;
    std::time_t              createdAt;
    std::vector<Instruction> code;
    std::size_t              pc = 0;

    std::array<std::uint16_t, NUM_VARS> vars{};
    std::array<bool, NUM_VARS>          declared{};
    std::vector<LogEntry>               logs;

    ProcessState  state = ProcessState::Ready;
    int           core = -1;
    std::uint64_t wakeCycle = 0;
    std::uint64_t delayLeft = 0;
    std::uint64_t quantumLeft = 0;

private:
    std::uint16_t readOperand(const Operand& o);
};

// Builds a random program of exactly `length` instructions (after loop expansion).
// FOR loops are generated randomly and can be nested up to 3 deep.
std::vector<Instruction> generateProgram(std::size_t length, std::mt19937& rng);

} // namespace csopesy

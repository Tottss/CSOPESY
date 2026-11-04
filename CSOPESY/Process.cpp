#include "Process.h"

#include <algorithm>

namespace csopesy {

const char* const VAR_NAMES[NUM_VARS] = {"a", "b", "c", "d", "e", "f", "g", "h"};

Process::Process(int id_, std::string name_, std::vector<Instruction> code_)
    : id(id_), name(std::move(name_)), createdAt(std::time(nullptr)), code(std::move(code_)) {}

std::uint16_t Process::readOperand(const Operand& o) {
    if (!o.isVar) return o.value;
    if (!declared[o.value]) { declared[o.value] = true; vars[o.value] = 0; } // auto-declare as 0
    return vars[o.value];
}

std::uint16_t Process::execute(int coreId) {
    const Instruction in = code[pc++];
    switch (in.op) {
    case Op::Print: {
        std::string msg;
        if (in.printVar != NO_VAR) {
            Operand v; v.isVar = true; v.value = in.printVar;
            msg = "Value from: " + std::to_string(readOperand(v));
        } else {
            msg = "Hello world from " + name + "!";
        }
        logs.push_back({std::time(nullptr), coreId, std::move(msg)});
        break;
    }
    case Op::Declare:
        vars[in.dst] = in.a.value;
        declared[in.dst] = true;
        break;
    case Op::Add: {
        std::uint32_t r = std::uint32_t(readOperand(in.a)) + std::uint32_t(readOperand(in.b));
        vars[in.dst] = static_cast<std::uint16_t>(std::min<std::uint32_t>(r, 65535u));
        declared[in.dst] = true;
        break;
    }
    case Op::Subtract: {
        std::int32_t r = std::int32_t(readOperand(in.a)) - std::int32_t(readOperand(in.b));
        vars[in.dst] = static_cast<std::uint16_t>(std::max<std::int32_t>(r, 0));
        declared[in.dst] = true;
        break;
    }
    case Op::Sleep:
        return in.a.value;
    }
    return 0;
}


// Program generation

namespace {

Operand randOperand(std::mt19937& rng) {
    Operand o;
    if (rng() % 2) { o.isVar = true; o.value = static_cast<std::uint16_t>(rng() % NUM_VARS); }
    else           { o.isVar = false; o.value = static_cast<std::uint16_t>(rng() % 500); }
    return o;
}

Instruction randSimple(std::mt19937& rng) {
    Instruction in;
    unsigned r = rng() % 100;
    in.dst = static_cast<std::uint8_t>(rng() % NUM_VARS);
    if (r < 30)       { in.op = Op::Print; }
    else if (r < 45)  { in.op = Op::Declare; in.a.value = static_cast<std::uint16_t>(rng() % 1000); }
    else if (r < 70)  { in.op = Op::Add;      in.a = randOperand(rng); in.b = randOperand(rng); }
    else if (r < 95)  { in.op = Op::Subtract; in.a = randOperand(rng); in.b = randOperand(rng); }
    else              { in.op = Op::Sleep;    in.a.value = static_cast<std::uint16_t>(1 + rng() % 10); }
    return in;
}

// Appends exactly `budget` expanded instructions to `out`.
void genBlock(std::size_t budget, int depth, std::vector<Instruction>& out, std::mt19937& rng) {
    std::size_t used = 0;
    while (used < budget) {
        std::size_t remain = budget - used;

        if (depth < 3 && remain >= 4 && rng() % 100 < 15) {
            std::size_t reps = 2 + rng() % 4;                         
            std::size_t maxBody = std::min<std::size_t>(remain / reps, 20);
            if (maxBody >= 1) {
                std::size_t bodyLen = 1 + rng() % maxBody;
                std::vector<Instruction> body;
                body.reserve(bodyLen);
                genBlock(bodyLen, depth + 1, body, rng);
                for (std::size_t i = 0; i < reps; ++i) out.insert(out.end(), body.begin(), body.end());
                used += reps * bodyLen;
                continue;
            }
        }
        out.push_back(randSimple(rng));
        ++used;
    }
}

} 

std::vector<Instruction> generateProgram(std::size_t length, std::mt19937& rng) {
    std::vector<Instruction> code;
    code.reserve(length);
    genBlock(length, 0, code, rng);
    return code;
}

} 

#include "Process.h"

#include <algorithm>
#include <cctype>
#include <sstream>

#include "MemoryManager.h"
#include "Utils.h"

namespace csopesy {

Process::Process(int id_, std::string name_, std::size_t memSize_, std::vector<Instruction> code_)
    : id(id_),
      name(std::move(name_)),
      createdAt(std::time(nullptr)),
      memorySize(memSize_),
      code(std::move(code_)) {}

void Process::declareVar(const std::string& varName, std::uint16_t val) {
    auto it = vars.find(varName);
    if (it != vars.end()) {
        it->second = val;
        return;
    }
    if (vars.size() < MAX_VARS) {
        vars.emplace(varName, val);
        varOrder.push_back(varName);
    }
}

std::uint16_t Process::readVar(const std::string& varName) {
    auto it = vars.find(varName);
    if (it != vars.end()) return it->second;
    if (vars.size() < MAX_VARS) {
        vars.emplace(varName, 0);
        varOrder.push_back(varName);
    }
    return 0;
}

void Process::writeVar(const std::string& varName, std::uint16_t val) {
    declareVar(varName, val);
}

std::uint16_t Process::readOperand(const Operand& o) {
    if (!o.isVar) return o.value;
    return readVar(o.varName);
}

std::string Process::formatSymbolTable() const {
    std::ostringstream ss;
    for (std::size_t i = 0; i < varOrder.size(); ++i) {
        if (i > 0) ss << ", ";
        auto it = vars.find(varOrder[i]);
        const std::uint16_t v = (it != vars.end()) ? it->second : 0;
        ss << varOrder[i] << "=" << v;
    }
    return ss.str();
}

std::string Process::violationMessage() const {
    return "Process " + name + " shut down due to memory access violation error that occurred at " +
           formatTimeHMS(violationTime) + ". " + formatHexAddr(violationAddr) + " invalid.";
}

ExecResult Process::execute(int coreId, MemoryManager& mem) {
    const Instruction in = code[pc++];
    switch (in.op) {
    case Op::Print: {
        std::string msg;
        if (!in.printVar.empty()) {
            mem.touchSymbolTable(id);
            msg = in.printPrefix + std::to_string(readVar(in.printVar));
        } else if (in.hasCustomPrint) {
            msg = in.printPrefix;
        } else {
            msg = "Hello world from " + name + "!";
        }
        logs.push_back({std::time(nullptr), coreId, std::move(msg)});
        break;
    }
    case Op::Declare:
        mem.touchSymbolTable(id);
        declareVar(in.dstVar, in.a.value);
        break;
    case Op::Add: {
        mem.touchSymbolTable(id);
        const std::uint32_t r = std::uint32_t(readOperand(in.a)) + std::uint32_t(readOperand(in.b));
        writeVar(in.dstVar, static_cast<std::uint16_t>(std::min<std::uint32_t>(r, 65535u)));
        break;
    }
    case Op::Subtract: {
        mem.touchSymbolTable(id);
        const std::int32_t r = std::int32_t(readOperand(in.a)) - std::int32_t(readOperand(in.b));
        writeVar(in.dstVar, static_cast<std::uint16_t>(std::max<std::int32_t>(r, 0)));
        break;
    }
    case Op::Sleep:
        return {in.a.value, false, 0};
    case Op::Read: {
        std::uint16_t val = 0;
        if (!mem.readUint16(id, in.memAddr, val)) {
            return {0, true, in.memAddr};
        }
        mem.touchSymbolTable(id);
        writeVar(in.dstVar, val);
        break;
    }
    case Op::Write: {
        std::uint16_t val = in.a.value;
        if (in.a.isVar) {
            mem.touchSymbolTable(id);
            val = readVar(in.a.varName);
        }
        if (!mem.writeUint16(id, in.memAddr, val)) {
            return {0, true, in.memAddr};
        }
        break;
    }
    }
    return {};
}


// Program generation & user instruction parsing

namespace {

constexpr std::size_t GEN_VAR_POOL = 16;

std::string randVarName(std::mt19937& rng) {
    return "v" + std::to_string(rng() % GEN_VAR_POOL);
}

Operand randOperand(std::mt19937& rng) {
    Operand o;
    if (rng() % 2) {
        o.isVar = true;
        o.varName = randVarName(rng);
    } else {
        o.isVar = false;
        o.value = static_cast<std::uint16_t>(rng() % 500);
    }
    return o;
}

std::uint32_t randAlignedAddr(std::size_t memorySize, std::mt19937& rng) {
    const std::size_t slots = std::max<std::size_t>(1, memorySize / 2);
    return static_cast<std::uint32_t>((rng() % slots) * 2);
}

Instruction randSimple(std::size_t memorySize, std::mt19937& rng) {
    Instruction in;
    const unsigned r = rng() % 100;
    in.dstVar = randVarName(rng);
    if (r < 20) {
        in.op = Op::Print;
    } else if (r < 35) {
        in.op = Op::Declare;
        in.a.value = static_cast<std::uint16_t>(rng() % 1000);
    } else if (r < 55) {
        in.op = Op::Add;
        in.a = randOperand(rng);
        in.b = randOperand(rng);
    } else if (r < 70) {
        in.op = Op::Subtract;
        in.a = randOperand(rng);
        in.b = randOperand(rng);
    } else if (r < 82) {
        in.op = Op::Read;
        in.memAddr = randAlignedAddr(memorySize, rng);
    } else if (r < 95) {
        in.op = Op::Write;
        in.memAddr = randAlignedAddr(memorySize, rng);
        in.a = randOperand(rng);
    } else {
        in.op = Op::Sleep;
        in.a.value = static_cast<std::uint16_t>(1 + rng() % 10);
    }
    return in;
}

// Appends exactly `budget` expanded instructions to `out`.
void genBlock(std::size_t budget,
              int depth,
              std::size_t memorySize,
              std::vector<Instruction>& out,
              std::mt19937& rng) {
    std::size_t used = 0;
    while (used < budget) {
        const std::size_t remain = budget - used;

        if (depth < 3 && remain >= 4 && rng() % 100 < 15) {
            const std::size_t reps = 2 + rng() % 4;
            const std::size_t maxBody = std::min<std::size_t>(remain / reps, 20);
            if (maxBody >= 1) {
                const std::size_t bodyLen = 1 + rng() % maxBody;
                std::vector<Instruction> body;
                body.reserve(bodyLen);
                genBlock(bodyLen, depth + 1, memorySize, body, rng);
                for (std::size_t i = 0; i < reps; ++i) {
                    out.insert(out.end(), body.begin(), body.end());
                }
                used += reps * bodyLen;
                continue;
            }
        }
        out.push_back(randSimple(memorySize, rng));
        ++used;
    }
}

std::string trimCopy(const std::string& s) {
    std::size_t b = 0;
    while (b < s.size() && std::isspace(static_cast<unsigned char>(s[b]))) ++b;
    std::size_t e = s.size();
    while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) --e;
    return s.substr(b, e - b);
}

std::string upperCopy(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::toupper(ch)); });
    return s;
}

bool isValidIdent(const std::string& s) {
    if (s.empty()) return false;
    const unsigned char first = static_cast<unsigned char>(s[0]);
    if (!std::isalpha(first) && s[0] != '_') return false;
    return std::all_of(s.begin() + 1, s.end(), [](unsigned char c) {
        return std::isalnum(c) || c == '_';
    });
}

bool parseSignedInt(const std::string& s, std::int64_t& out) {
    if (s.empty()) return false;
    std::size_t i = (s[0] == '+' || s[0] == '-') ? 1 : 0;
    if (i >= s.size()) return false;
    for (; i < s.size(); ++i) {
        if (!std::isdigit(static_cast<unsigned char>(s[i]))) return false;
    }
    try {
        out = std::stoll(s);
    } catch (...) {
        return false;
    }
    return true;
}

std::uint16_t clampU16(std::int64_t v) {
    if (v <= 0) return 0;
    if (v >= 65535) return 65535;
    return static_cast<std::uint16_t>(v);
}

bool parseHexAddr(const std::string& s, std::uint32_t& out) {
    if (s.size() < 3 || s[0] != '0' || (s[1] != 'x' && s[1] != 'X')) return false;
    for (std::size_t i = 2; i < s.size(); ++i) {
        if (!std::isxdigit(static_cast<unsigned char>(s[i]))) return false;
    }
    try {
        const unsigned long long v = std::stoull(s.substr(2), nullptr, 16);
        if (v > 0xFFFFFFFFULL) return false;
        out = static_cast<std::uint32_t>(v);
    } catch (...) {
        return false;
    }
    return true;
}

bool parseOperandToken(const std::string& s, Operand& out) {
    std::int64_t num = 0;
    if (parseSignedInt(s, num)) {
        out.isVar = false;
        out.value = clampU16(num);
        return true;
    }
    if (isValidIdent(s)) {
        out.isVar = true;
        out.varName = s;
        return true;
    }
    return false;
}

// Splits `raw` on `;` outside quotes and `[...]` / `(...)`.
bool splitStatements(const std::string& raw, std::vector<std::string>& stmts, std::string& error) {
    stmts.clear();
    bool inQuotes = false;
    int bracketDepth = 0;
    int parenDepth = 0;
    std::size_t start = 0;

    for (std::size_t i = 0; i < raw.size(); ++i) {
        const char ch = raw[i];
        if (inQuotes) {
            if (ch == '\\' && i + 1 < raw.size()) {
                ++i;
            } else if (ch == '"') {
                inQuotes = false;
            }
            continue;
        }
        if (ch == '"') {
            inQuotes = true;
        } else if (ch == '[') {
            ++bracketDepth;
        } else if (ch == ']') {
            if (--bracketDepth < 0) { error = "Unmatched ']'."; return false; }
        } else if (ch == '(') {
            ++parenDepth;
        } else if (ch == ')') {
            if (--parenDepth < 0) { error = "Unmatched ')'."; return false; }
        } else if (ch == ';' && bracketDepth == 0 && parenDepth == 0) {
            std::string seg = trimCopy(raw.substr(start, i - start));
            if (seg.empty()) { error = "Empty instruction."; return false; }
            stmts.push_back(std::move(seg));
            start = i + 1;
        }
    }

    if (inQuotes || bracketDepth != 0 || parenDepth != 0) {
        error = "Unclosed delimiter in instructions.";
        return false;
    }

    std::string tail = trimCopy(raw.substr(start));
    if (!tail.empty()) {
        stmts.push_back(std::move(tail));
    }
    return true;
}

// Strips one matching outer `(...)` pair if the entire string is wrapped in it.
std::string unwrapOuterParens(const std::string& s) {
    std::string cur = trimCopy(s);
    if (cur.size() >= 2 && cur.front() == '(' && cur.back() == ')') {
        bool inQuotes = false;
        int depth = 0;
        bool wrapsAll = true;
        for (std::size_t i = 0; i < cur.size(); ++i) {
            const char ch = cur[i];
            if (inQuotes) {
                if (ch == '\\' && i + 1 < cur.size()) ++i;
                else if (ch == '"') inQuotes = false;
                continue;
            }
            if (ch == '"') inQuotes = true;
            else if (ch == '(') ++depth;
            else if (ch == ')') {
                --depth;
                if (depth == 0 && i + 1 < cur.size()) {
                    wrapsAll = false;
                    break;
                }
            }
        }
        if (wrapsAll && depth == 0) {
            return trimCopy(cur.substr(1, cur.size() - 2));
        }
    }
    return cur;
}

std::vector<std::string> splitArgs(const std::string& s) {
    std::vector<std::string> args;
    std::string cur;
    for (char ch : s) {
        if (std::isspace(static_cast<unsigned char>(ch)) || ch == ',') {
            if (!cur.empty()) {
                args.push_back(std::move(cur));
                cur.clear();
            }
        } else {
            cur.push_back(ch);
        }
    }
    if (!cur.empty()) args.push_back(std::move(cur));
    return args;
}

bool parseQuotedLiteral(const std::string& s, std::size_t pos, std::string& lit, std::size_t& endPos) {
    if (pos >= s.size() || s[pos] != '"') return false;
    lit.clear();
    for (std::size_t i = pos + 1; i < s.size(); ++i) {
        const char ch = s[i];
        if (ch == '\\' && i + 1 < s.size()) {
            const char nxt = s[i + 1];
            if (nxt == '"' || nxt == '\\') {
                lit.push_back(nxt);
                ++i;
                continue;
            }
        }
        if (ch == '"') {
            endPos = i + 1;
            return true;
        }
        lit.push_back(ch);
    }
    return false;
}

bool parsePrintArgs(const std::string& rest, Instruction& out, std::string& error) {
    std::string body = unwrapOuterParens(rest);
    out.op = Op::Print;
    if (body.empty()) {
        out.hasCustomPrint = false;
        return true;
    }

    out.hasCustomPrint = true;
    if (body[0] == '"') {
        std::string lit;
        std::size_t endPos = 0;
        if (!parseQuotedLiteral(body, 0, lit, endPos)) {
            error = "Malformed PRINT string literal.";
            return false;
        }
        out.printPrefix = std::move(lit);
        std::string rem = trimCopy(body.substr(endPos));
        if (rem.empty()) return true;
        if (rem[0] != '+') {
            error = "Expected '+' after PRINT string literal.";
            return false;
        }
        std::string var = trimCopy(rem.substr(1));
        if (!isValidIdent(var)) {
            error = "Invalid variable in PRINT.";
            return false;
        }
        out.printVar = std::move(var);
        return true;
    }

    if (isValidIdent(body)) {
        out.printPrefix.clear();
        out.printVar = body;
        return true;
    }

    error = "Invalid PRINT arguments.";
    return false;
}

bool parseBlock(const std::string& raw,
                int depth,
                bool enforceTopCount,
                std::vector<Instruction>& out,
                std::string& error) {
    constexpr std::size_t MAX_EXPANDED = 100000;

    std::vector<std::string> stmts;
    if (!splitStatements(raw, stmts, error)) return false;

    if (enforceTopCount) {
        if (stmts.empty() || stmts.size() > 50) {
            error = "Instruction count must be between 1 and 50.";
            return false;
        }
    } else if (stmts.empty()) {
        error = "FOR body cannot be empty.";
        return false;
    }

    for (const std::string& stmt : stmts) {
        std::size_t i = 0;
        while (i < stmt.size() && (std::isalpha(static_cast<unsigned char>(stmt[i])) || stmt[i] == '_')) {
            ++i;
        }
        if (i == 0) {
            error = "Missing opcode.";
            return false;
        }
        const std::string op = upperCopy(stmt.substr(0, i));
        const std::string rest = trimCopy(stmt.substr(i));

        if (op == "PRINT") {
            Instruction in;
            if (!parsePrintArgs(rest, in, error)) return false;
            out.push_back(std::move(in));
        } else if (op == "DECLARE") {
            auto args = splitArgs(unwrapOuterParens(rest));
            std::int64_t val = 0;
            if (args.size() != 2 || !isValidIdent(args[0]) || !parseSignedInt(args[1], val)) {
                error = "Invalid DECLARE arguments.";
                return false;
            }
            Instruction in;
            in.op = Op::Declare;
            in.dstVar = args[0];
            in.a.isVar = false;
            in.a.value = clampU16(val);
            out.push_back(std::move(in));
        } else if (op == "ADD" || op == "SUBTRACT") {
            auto args = splitArgs(unwrapOuterParens(rest));
            Operand a, b;
            if (args.size() != 3 || !isValidIdent(args[0]) ||
                !parseOperandToken(args[1], a) || !parseOperandToken(args[2], b)) {
                error = "Invalid arithmetic arguments.";
                return false;
            }
            Instruction in;
            in.op = (op == "ADD") ? Op::Add : Op::Subtract;
            in.dstVar = args[0];
            in.a = std::move(a);
            in.b = std::move(b);
            out.push_back(std::move(in));
        } else if (op == "SLEEP") {
            auto args = splitArgs(unwrapOuterParens(rest));
            std::int64_t ticks = 0;
            if (args.size() != 1 || !parseSignedInt(args[0], ticks) || ticks < 0) {
                error = "Invalid SLEEP arguments.";
                return false;
            }
            Instruction in;
            in.op = Op::Sleep;
            in.a.isVar = false;
            in.a.value = static_cast<std::uint16_t>(std::min<std::int64_t>(ticks, 255));
            out.push_back(std::move(in));
        } else if (op == "READ") {
            auto args = splitArgs(unwrapOuterParens(rest));
            std::uint32_t addr = 0;
            if (args.size() != 2 || !isValidIdent(args[0]) || !parseHexAddr(args[1], addr)) {
                error = "Invalid READ arguments.";
                return false;
            }
            Instruction in;
            in.op = Op::Read;
            in.dstVar = args[0];
            in.memAddr = addr;
            out.push_back(std::move(in));
        } else if (op == "WRITE") {
            auto args = splitArgs(unwrapOuterParens(rest));
            std::uint32_t addr = 0;
            Operand valOp;
            if (args.size() != 2 || !parseHexAddr(args[0], addr) || !parseOperandToken(args[1], valOp)) {
                error = "Invalid WRITE arguments.";
                return false;
            }
            Instruction in;
            in.op = Op::Write;
            in.memAddr = addr;
            in.a = std::move(valOp);
            out.push_back(std::move(in));
        } else if (op == "FOR") {
            if (depth >= 3) {
                error = "FOR loop nesting exceeds depth 3.";
                return false;
            }
            std::string body = unwrapOuterParens(rest);
            if (body.empty() || body[0] != '[') {
                error = "Invalid FOR syntax.";
                return false;
            }
            bool inQuotes = false;
            int brDepth = 0;
            std::size_t closeBr = std::string::npos;
            for (std::size_t k = 0; k < body.size(); ++k) {
                const char ch = body[k];
                if (inQuotes) {
                    if (ch == '\\' && k + 1 < body.size()) ++k;
                    else if (ch == '"') inQuotes = false;
                    continue;
                }
                if (ch == '"') inQuotes = true;
                else if (ch == '[') ++brDepth;
                else if (ch == ']') {
                    if (--brDepth == 0) {
                        closeBr = k;
                        break;
                    }
                }
            }
            if (closeBr == std::string::npos) {
                error = "Unclosed '[' in FOR.";
                return false;
            }
            std::string inner = body.substr(1, closeBr - 1);
            std::string after = trimCopy(body.substr(closeBr + 1));
            if (after.empty() || after[0] != ',') {
                error = "Missing repeat count in FOR.";
                return false;
            }
            std::int64_t reps = 0;
            if (!parseSignedInt(trimCopy(after.substr(1)), reps) || reps < 0 || reps > 100000) {
                error = "Invalid FOR repeat count.";
                return false;
            }
            std::vector<Instruction> expandedBody;
            if (!parseBlock(inner, depth + 1, false, expandedBody, error)) return false;
            if (out.size() + expandedBody.size() * static_cast<std::size_t>(reps) > MAX_EXPANDED) {
                error = "Expanded FOR loop exceeds instruction limit.";
                return false;
            }
            for (std::int64_t r = 0; r < reps; ++r) {
                out.insert(out.end(), expandedBody.begin(), expandedBody.end());
            }
        } else {
            error = "Unknown opcode '" + op + "'.";
            return false;
        }

        if (out.size() > MAX_EXPANDED) {
            error = "Expanded instructions exceed limit.";
            return false;
        }
    }

    return true;
}

} // namespace

std::vector<Instruction> generateProgram(std::size_t length, std::size_t memorySize, std::mt19937& rng) {
    std::vector<Instruction> code;
    code.reserve(length);
    genBlock(length, 0, memorySize, code, rng);
    return code;
}

bool parseUserInstructions(const std::string& raw, std::vector<Instruction>& out, std::string& error) {
    out.clear();
    error.clear();
    return parseBlock(raw, 0, true, out, error);
}

} // namespace csopesy

#pragma once
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <sstream>
#include <string>

namespace csopesy {

// "MM/DD/YYYY HH:MM:SSAM"
inline std::string formatTime(std::time_t t) {
    std::tm tmv{};
#ifdef _WIN32
    localtime_s(&tmv, &t);
#else
    localtime_r(&t, &tmv);
#endif
    char buf[40];
    std::strftime(buf, sizeof buf, "%m/%d/%Y %I:%M:%S%p", &tmv);
    return buf;
}

// "HH:MM:SS"
inline std::string formatTimeHMS(std::time_t t) {
    std::tm tmv{};
#ifdef _WIN32
    localtime_s(&tmv, &t);
#else
    localtime_r(&t, &tmv);
#endif
    char buf[16];
    std::strftime(buf, sizeof buf, "%H:%M:%S", &tmv);
    return buf;
}

inline std::string formatHexAddr(std::uint32_t addr) {
    std::ostringstream ss;
    ss << "0x" << std::hex << addr;
    return ss.str();
}

inline bool isPowerOfTwoInRange(std::uint64_t v, std::uint64_t lo, std::uint64_t hi) {
    return v >= lo && v <= hi && (v & (v - 1)) == 0;
}

inline void clearScreen() {
#ifdef _WIN32
    std::system("cls");
#else
    std::system("clear");
#endif
}

}

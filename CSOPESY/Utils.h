#pragma once
#include <cstdlib>
#include <ctime>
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

inline void clearScreen() {
#ifdef _WIN32
    std::system("cls");
#else
    std::system("clear");
#endif
}

} 
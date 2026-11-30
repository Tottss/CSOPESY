cmake_minimum_required(VERSION 3.16)
project(CSOPESY LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)

add_executable(csopesy
    CSOPESY/main.cpp
    CSOPESY/Config.cpp
    CSOPESY/MemoryManager.cpp
    CSOPESY/Process.cpp
    CSOPESY/Scheduler.cpp
    CSOPESY/Console.cpp
)

target_link_libraries(csopesy PRIVATE Threads::Threads)

if(WIN32)
    target_compile_definitions(csopesy PRIVATE NOMINMAX)
endif()

if(MSVC)
    target_compile_options(csopesy PRIVATE /W3)
else()
    target_compile_options(csopesy PRIVATE -Wall -Wextra)
endif()

add_custom_command(TARGET csopesy POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/CSOPESY/config.txt"
        "$<TARGET_FILE_DIR:csopesy>/config.txt"
)

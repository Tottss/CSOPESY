CSOPESY Major Output: Multitasking OS with Demand Paging and CLI
Group members: Saoud A. Abdulrahman, Jeruel I. Fabricante, and Anousheh Monick R. Galvez
Entry file (main function): CSOPESY/main.cpp

HOW TO RUN (Visual Studio - Windows)
1. Open CSOPESY.slnx in Visual Studio 2022 (17.10+) or Visual Studio 2026.
   (If asked to retarget the platform toolset, accept - v143 = VS2022, v145 = VS2026.)
2. Select x64 + Debug (or Release), then press Ctrl+F5.
3. config.txt is read from the working directory (project folder when debugging,
   and it is also copied next to the .exe after each build).
   Edit config.txt only - no recompiling needed.

HOW TO RUN (macOS / Linux / CMake)
1. Configure and build:
   cmake -B build
   cmake --build build
2. Run from build/ (config.txt is copied there automatically) or from CSOPESY/:
   cd build && ./csopesy
   (Or compile directly without CMake:
    g++ -std=c++17 -O2 -pthread CSOPESY/*.cpp -o csopesy && cd CSOPESY && ../csopesy
    Use clang++ instead of g++ on macOS if preferred.)

COMMANDS
 initialize                              read config.txt and start the scheduler (required first)
 screen -s <name> <mem>                  create a process with <mem> bytes and attach to its screen
 screen -c <name> <mem> "<instructions>" create a process with 1-50 custom instructions and attach
 screen -r <name>                        re-attach to a running process (or report violation/not found)
 screen -ls                              CPU utilization + running/finished processes
 process-smi                             summarized CPU and memory usage per resident process
 vmstat                                  detailed memory, CPU tick, and paging counters
 scheduler-start                         generate dummy processes (p01, p02, ...) every batch-process-freq cycles
 scheduler-stop                          stop generating dummy processes
 report-util                             save the "screen -ls" report to csopesy-log.txt
 clear                                   clear the screen and reprint the banner
 exit                                    leave a process screen / quit the emulator
 Inside a process screen: process-smi, exit

CONFIG (config.txt)
 num-cpu [1,128] | scheduler "fcfs"|"rr" | quantum-cycles | batch-process-freq
 min-ins | max-ins | delay-per-exec
 max-overall-mem | mem-per-frame | min-mem-per-proc | max-mem-per-proc  (powers of 2 in [64, 65536])
 optional extra: tick-ms (real milliseconds per CPU cycle, default 5)

FILES
 Config.*         config.txt parsing + validation
 MemoryManager.*  demand paging allocator, LRU eviction, csopesy-backing-store.txt persistence
 Process.*        instructions (PRINT/DECLARE/ADD/SUBTRACT/SLEEP/READ/WRITE/FOR), 32-var symbol table, parser
 Scheduler.*      tick-based FCFS / Round-Robin scheduler, memory/utilization reports
 Console.*        command interpreter, main menu, screen multiplexer

CSOPESY Major Output: Process Scheduler and CLI
Group members: Saoud A. Abdulrahman, Jeruel I. Fabricante, and Anousheh Monick R. Galvez
Entry file (main function): CSOPESY/main.cpp

HOW TO RUN
1. Open CSOPESY.slnx in Visual Studio 2022 (17.10+) or Visual Studio 2026.
   (If asked to retarget the platform toolset, accept - v143 = VS2022, v145 = VS2026.)
2. Select x64 + Debug (or Release), then press Ctrl+F5.
3. config.txt is read from the working directory (project folder when debugging,
   and it is also copied next to the .exe after each build).
   Edit config.txt only - no recompiling needed.

COMMANDS
 initialize        read config.txt and start the scheduler (required first)
 screen -s <name>  create a process and attach to its screen
 screen -r <name>  re-attach to a running process (not found if finished)
 screen -ls        CPU utilization + running/finished processes
 scheduler-start   generate dummy processes (p01, p02, ...) every batch-process-freq cycles
 scheduler-stop    stop generating dummy processes
 report-util       save the "screen -ls" report to csopesy-log.txt
 exit              leave a process screen / quit the emulator
 Inside a process screen: process-smi, exit

CONFIG (config.txt)
 num-cpu [1,128] | scheduler "fcfs"|"rr" | quantum-cycles | batch-process-freq
 min-ins | max-ins | delay-per-exec
 optional extra: tick-ms (real milliseconds per CPU cycle, default 5)

FILES
 Config.*     config.txt parsing + validation
 Process.*    instructions (PRINT/DECLARE/ADD/SUBTRACT/SLEEP/FOR), random program generator
 Scheduler.*  tick-based FCFS / Round-Robin scheduler, reports
 Console.*    command interpreter, main menu, screen multiplexer

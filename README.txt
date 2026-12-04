CSOPESY MO2 - OS Emulator (Multitasking OS with Memory Management)

GROUP MEMBERS
  Chua
  Lim
  Ong
  Xu

ENTRY POINT
  The main function is in src/main.cpp.

REQUIREMENTS
  Windows with MSYS2 MinGW-w64 (g++ with C++17 support, mingw32-make).

BUILD
  Open a terminal in this folder and run:
    mingw32-make
  or, without make:
    g++ -std=c++17 -iquote include src/*.cpp -o main.exe

RUN
  Run from this folder, so config.txt is found:
    .\main.exe
  Type "initialize" first. It reads config.txt.

COMMANDS (main menu)
  initialize                                  read config.txt and start the scheduler
  screen -s <name> <memory>                   create a process with random instructions
  screen -c <name> <memory> "<instructions>"  create a process with 1-50 instructions, separated by ;
  screen -r <name>                            open a running process's screen
  screen -ls                                  CPU utilization, running and finished processes
  scheduler-start / scheduler-stop            start / stop generating processes
  report-util                                 save the screen -ls report to csopesy-log.txt
  process-smi                                 CPU and memory summary
  vmstat                                      memory, CPU ticks and paging statistics
  exit                                        quit
  Inside a process screen: process-smi (process info and logs), exit (back to main menu).

  Memory sizes must be a power of 2 from 64 to 65536 bytes.
  Example: screen -c p1 2048 "DECLARE x 10; WRITE 0x500 x; READ y 0x500; PRINT(\"y=\" + y)"

CONFIG.TXT
  One "key value" per line:
    num-cpu, scheduler ("fcfs" or "rr"), quantum-cycles, batch-process-freq,
    min-ins, max-ins, delays-per-exec (delay-per-exec also accepted),
    max-overall-mem, mem-per-frame, min-mem-per-proc, max-mem-per-proc
  Save it as plain text (UTF-8 without BOM, or ANSI).

OUTPUT FILES
  csopesy-log.txt            written by report-util
  csopesy-backing-store.txt  backing store (pages swapped out of memory), reset on initialize

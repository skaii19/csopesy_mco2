# CSOPESY MO2 - OS Emulator
**Multitasking Operating System with Memory Management**

## Group Members
* Chua
* Lim
* Ong
* Xu

---

## Overview & Entry Point
* **Main Entry Point:** `src/main.cpp`
* **Requirements:** Windows with MSYS2 MinGW-w64 (`g++` with C++17 support and `mingw32-make`).

---

## Setup & Execution

### 1. Build
Open a terminal in the project root folder and compile using `make`:
```bash
mingw32-make
```
*Alternative (without `make`):*
```bash
g++ -std=c++17 -iquote include src/*.cpp -o main.exe
```

### 2. Run
Run the executable from the root folder so it can find `config.txt`:
```bash
.\main.exe
```
> **Note:** Type `initialize` first so the emulator loads `config.txt` before running other commands.

---

## Commands

### Main Menu
| Command | Description |
| :--- | :--- |
| `initialize` | Reads `config.txt` and starts the CPU scheduler. |
| `screen -s <name> <memory>` | Creates a new process with random instructions. |
| `screen -c <name> <memory> "<instructions>"` | Creates a process with 1–50 custom instructions (separated by `;`). |
| `screen -r <name>` | Opens an active process's console screen. |
| `screen -ls` | Shows CPU utilization along with running and finished processes. |
| `scheduler-start` / `scheduler-stop` | Starts or stops automatic process generation. |
| `report-util` | Saves the `screen -ls` report to `csopesy-log.txt`. |
| `process-smi` | Displays a summary of CPU and memory usage. |
| `vmstat` | Shows detailed memory, CPU cycle, and paging statistics. |
| `exit` | Quits the emulator. |

### Inside a Process Screen
* `process-smi` — Displays the current process's details and logs.
* `exit` — Returns to the main menu.


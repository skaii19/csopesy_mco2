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

### Memory Rules & Example
* **Memory Size:** Must be a power of 2 between **64** and **65536** bytes.
* **Example:**
  ```bash
  screen -c p1 2048 "DECLARE x 10; WRITE 0x500 x; READ y 0x500; PRINT(\"y=\" + y)"
  ```

---

## Configuration (`config.txt`)
Save `config.txt` as plain text (**UTF-8 without BOM** or **ANSI**) with one `key value` pair per line:

* `num-cpu` — Number of virtual CPU cores
* `scheduler` — Scheduling algorithm (`"fcfs"` or `"rr"`)
* `quantum-cycles` — Time slice for Round Robin (`rr`) scheduling
* `batch-process-freq` — How often new processes are generated automatically
* `min-ins` / `max-ins` — Minimum and maximum instructions per process
* `delays-per-exec` — Delay per instruction execution (`delay-per-exec` also accepted)
* `max-overall-mem` — Total system memory in bytes
* `mem-per-frame` — Size of each memory frame/page in bytes
* `min-mem-per-proc` / `max-mem-per-proc` — Minimum and maximum memory allowed per process in bytes

---

## Output Files
* **`csopesy-log.txt`** — Saved when running `report-util`.
* **`csopesy-backing-store.txt`** — Backing store for memory pages swapped out of RAM (reset when running `initialize`).

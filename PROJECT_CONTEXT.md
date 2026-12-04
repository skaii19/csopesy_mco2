# Project Context

CSOPESY Major Output 2: a command-line OS emulator in C++17. It extends the MO1 process scheduler with demand-paged memory management.
Developers (as printed in the header): Chua, Lim, Ong, Xu.

Requirements: `MO2_REQUIREMENTS.md`. Status, bugs and test log: `MO2_PROGRESS.md`.

## Build and run

From the project folder (MSYS2 MinGW on Windows):

```
mingw32-make            (or: g++ -std=c++17 -Wall -Wextra -iquote include src/*.cpp -o main.exe)
.\main.exe
```

- Run from the project folder: `config.txt` and the output files are opened relative to the working directory.
- `-iquote include` (not `-I`) stops `include/process.h` from shadowing the Windows system `<process.h>`.
- The Makefile uses wildcards, so a new `.cpp` or `.h` is picked up without editing it.
- `.vscode/tasks.json` builds only the active file, so it cannot build this project. Use the Makefile.

Output files: `csopesy-log.txt` (`report-util`), `csopesy-backing-store.txt` (backing store, truncated on `initialize`).

## Files

| File | Role |
|---|---|
| `src/main.cpp` | Entry point. Creates a `Console` and calls `run()`. |
| `console.h/.cpp` | Main menu loop, command parsing, process screens, report text (`screen -ls`, `report-util`, `process-smi`, `vmstat`). Also holds the `screen -c` instruction parser (static functions). |
| `config.h/.cpp` | `Config` struct and `Config::load` (bool + error string, no exceptions). |
| `instruction.h` | `InstructionType`, `Operand`, `Instruction` (plus `address` and `message` for MO2). |
| `process.h/.cpp` | `Process`: instruction list, variables, logs, state, `executeNext(MemoryManager*)`. |
| `processGen.h/.cpp` | Random processes for `scheduler-start` and `screen -s`. FOR loops are flattened when generated. |
| `cpuCore.h/.cpp` | One CPU core: holds a process, counts quantum ticks, runs one instruction per tick (or one delay tick). |
| `scheduler.h/.cpp` | Ready queue, sleep list, cores, tick loop thread, process creation, snapshots for the console (`getReport`, `getVmStat`). Owns the `MemoryManager`. Counts idle/active CPU ticks. |
| `memoryManager.h/.cpp` | Demand paging: frames, per-process pages, FIFO replacement, backing store file, statistics. |
| `utils.h/.cpp` | `getTimeNow()` (MM/DD/YYYY HH:MM:SSAM) and `getClockTime()` (HH:MM:SS). |

## Architecture

**Threads.** The console thread reads input. One worker thread (`Scheduler::loop`) runs ticks. One tick is 1 ms; the loop catches up with the real clock because Windows sleeps in about 16 ms steps.

**Locking.** `Scheduler::mtx` is held for each whole tick and by every public `Scheduler` method. The console never touches `Process` or `MemoryManager` directly; it gets copies (`ProcessInfo`, `SystemReport`). `MemoryManager` has no lock of its own, so it must only be called with `mtx` held.

**One tick (`Scheduler::tick`).**
1. Idle cores take processes from the ready queue.
2. Each core runs one instruction, or one delay tick. Page faults are handled inside the instruction. Before that, each core adds 1 to `idleTicks` (no process) or `activeTicks` (has a process, including delay ticks) for `vmstat`.
3. Sleeping processes count down. Woken ones go back to the ready queue.
4. Finished or terminated processes leave their core and their memory is released. Sleeping ones go to the sleep list. Under RR, a process whose quantum is used up goes to the back of the ready queue.
5. Idle cores are refilled.
6. If generating, a new process is created every `batch-process-freq` ticks.

**Process states.** `READY`, `RUNNING`, `SLEEPING`, `FINISHED`, `TERMINATED`. `TERMINATED` means shut down by an access violation; the time and address are stored on the process.

**Memory model.**
- Each process has a virtual address space `[0, size)`, split into pages of `mem-per-frame` bytes. Page data is stored per process (`ProcessMemory::pages`); a frame records which process and page occupy it.
- Page 0 holds the 64-byte symbol table. The 32-variable limit is enforced by `declare_variable`. Variable values themselves are kept in `Process::variables`.
- A READ or WRITE first checks bounds (violation if the 2 bytes do not fit), then makes each needed page resident: a free frame if any, else the oldest frame in the FIFO is evicted.
- Page-out writes the page to the backing store file; page-in reads it back from there. See "Backing store" below.
- uint16 values are stored little-endian.

## Backing store

The backing store is the file `csopesy-backing-store.txt` (spec p. 2 and 4: pages are evicted to it and brought back from it, by writing and reading the file). The program keeps it open for the whole run.

**Layout.** One header line, then fixed-length lines called slots. Each used slot holds one swapped-out page:

```
# CSOPESY backing store: one fixed-length line per swapped-out page (FIFO replacement). FREE = unused slot.
PID 1          PAGE 0     PROCESS Z                DATA 00000000000000000000000000000000921000...
PID 1          PAGE 1     PROCESS Z                DATA 00000000000000000000000000000000931000...
FREE
```

- The fields are padded to fixed widths, so the DATA starts at character 56 of every line. DATA is 2 hex digits per byte of the page, in address order. A uint16 is little-endian: 4242 (0x1092) appears as `9210`.
- Every line is exactly `56 + 2 × mem-per-frame + 1` bytes long (185 for 64-byte frames). So slot *n* always starts at byte `header length + n × line length`, and the program can jump straight to it with `seekp` or `seekg` instead of searching the file.
- A `FREE` line is an empty slot, reused by the next page-out. The file grows only when more pages are swapped out at once than ever before.
- The file is opened in binary mode so `\n` stays one byte on Windows. Otherwise the line length, and every slot position, would be off.

**Page-out** (`evict_frame`): FIFO picks the victim frame. Its page gets a slot (`take_slot`: a free one, or a new one at the end), its bytes are written there (`write_slot`), and the page is marked swapped out. The frame is now free.

**Page-in** (`restore_page`, on a page fault): the page's slot is read from the file (`read_slot`). The program checks that the line still says this PID and page and that the DATA is valid hex, then copies the bytes into the page. The slot is then marked `FREE`. A page that was never swapped out (first touch) starts as all zeros.

**Process ends** (`release`): its slots are marked `FREE`.

**Keeping the file correct while people look at it** (`flush_backing_store`, called from `Scheduler::tick`, works every 100 ms):
- It flushes buffered writes, so anyone opening the file sees the current slots.
- If the file was deleted, or its size or header is wrong because someone truncated it or wrote over it, it is recreated with every current slot.
- An edit that keeps the layout is respected. If someone changes the DATA of a swapped-out page, the process reads the edited value when that page comes back in.

**Backup copy.** `ProcessMemory::pages` also keeps each page's bytes. It is used only when a slot cannot be read (the file was deleted or damaged between two checks), and to recreate the file. In normal operation every page-in reads from the file.

**Cost.** Each page-out and page-in touches one line, so the cost is the same whether the file has 10 lines or 50,000. Measured: about 10,000 page-outs per 5 s, steady for 60 s, with 51,000 swapped-out pages (9 MB).

## Conventions

- Avoid adding new source files. Put new code in the existing files.
- C++17 only (no `contains()` and other C++20 features). Build must stay free of warnings with `-Wall -Wextra`.
- Comments are short, lowercase, and explain why.
- Files use CRLF line endings in the Windows working copy; git stores LF.
- Config keys use the spec's spelling with hyphens.

## Development workflow

1. Pick one item from `MO2_PROGRESS.md` and agree on its scope and design decisions first.
2. Implement it with the smallest change that fits the existing structure.
3. Build with no errors or warnings.
4. Test: the item's own cases, then the MO1 regression checks in `MO2_PROGRESS.md`.
5. Update `MO2_PROGRESS.md` (status, test log, new bugs) and, if the design changed, this file.
6. Review the diff (`git diff`) before committing.

## Git notes

- `main.exe` and `csopesy-backing-store.txt` are build and run outputs; they should not be committed. There is no `.gitignore` yet.
- The last commit (`stuff`) does not build; the working copy does.

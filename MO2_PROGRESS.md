# MO2 Progress

Last updated: 2026-12-05. Requirement IDs refer to `MO2_REQUIREMENTS.md`.

## 1. Requirement status

| ID | Status | Notes |
|---|---|---|
| CFG-1, CFG-2 | Done | Unchanged from MO1. |
| CFG-3 | Partial | `delays-per-exec` spelling not accepted (B-4). |
| CFG-4, CFG-5 | Done | Keys stored and validated: power of 2, [64, 65536], min ≤ max, frame ≤ total. A config without these keys now fails `initialize`. |
| CFG-6 | Done | Random power of 2 between min and max (`ProcessGenerator::randomMemSize`). |
| CMD-1 | Done | Random instructions are generated for the user's size (B-1 fixed). |
| CMD-2 | Done | Non-numeric input no longer crashes. |
| CMD-3 | Done | See section 2. |
| CMD-4 | Done | Unchanged from MO1. |
| CMD-5 | Done | Time is local 24-hour; address printed as uppercase hex, e.g. `0x900`. |
| CMD-6 | Not started | Main menu has no `process-smi`. Inside a screen, `process-smi` shows the process (MO1 behavior). |
| CMD-7 | Not started | No `vmstat`. No idle/active tick counters yet. |
| INS-1 to INS-4 | Done | |
| INS-5, INS-6 | Partial | Limit of 32 enforced and page 0 faults in; values are kept in a map, not in the page bytes (decision A-5). |
| INS-7 | Done | |
| INS-8 | Done | Generated addresses are even and always in range (decision A-10). |
| INS-9 | Done | Verified, prints `Result: 15`. |
| MEM-1 to MEM-3 | Done | FIFO replacement. Verified under heavy paging. |
| MEM-4 | Partial | File exists and is readable, but grows without limit (B-2) and the program aborts if it is deleted or edited mid-run (B-3). |
| MEM-5 | Done | |
| MEM-6 | Partial | Fault is resolved within the same tick; no extra tick cost (decision A-7). |
| MEM-7, MEM-8 | Done | |
| MO1-1 | Done | Regression checks passed (section 4). |
| DEL-3 | Not started | No `README.txt`. |
| DEL-4 | Not started | PPT. |

## 2. Implemented so far

**Build fixes.** `memoryManager.cpp` had been written against a different header (namespace, `config_`, snake_case fields, C++20 `contains`). Fixed to match `memoryManager.h`. Added `#include <vector>`. Removed the broken `vmstat` stub.

**Config.** The four memory keys are parsed, stored and validated (`config.cpp`). `config.txt` has test values for them.

**Memory wiring.**
- `Scheduler` owns a `MemoryManager`. It allocates when a process is created and releases when it finishes or is terminated.
- `CPUCore::tick` passes the manager to `Process::executeNext`, so faults happen only on a core.
- `MemoryManager::allocate` accepts any power of 2 in [64, 65536]; the min/max check moved to the generator.
- `declare_variable` limit fixed from `>` to `>=` (it allowed 33).

**Instructions (`process.cpp`).**
- READ and WRITE go through the memory manager.
- PRINT prints `"text"`, `var` or `"text" + var`. Generated PRINTs still print `Hello world from <name>!`.
- New variables go through `ensureVar` (symbol table page fault, 32 limit).
- `resolve` no longer creates a variable when reading an undeclared one.
- An `AccessViolation` sets `TERMINATED` and stores the time and address.

**`screen -c` (`console.cpp`).**
- Reads `screen -c <name> [<size>] "<instructions>"`.
- Text between the first and last `"` is the instruction string; `\"` becomes `"`.
- Splits on `;` outside quotes, skips empty pieces, requires 1 to 50 instructions.
- Each piece is parsed by `parseInstruction`. Supported: DECLARE, ADD, SUBTRACT, SLEEP, READ, WRITE, PRINT. Not supported: FOR.
- Errors print `Invalid command. (<reason>)` or `Invalid memory allocation.`

**Console.** New `screen -r` violation message. `screen -ls` and `report-util` show `Terminated`. `screen -s` validates size without crashing.

**Generator.** Picks a memory size and fills READ (target, address) and WRITE (address, value).

Files changed: `config.txt`, `include/` cpuCore.h, instruction.h, memoryManager.h, process.h, processGen.h, scheduler.h, utils.h, `src/` config.cpp, console.cpp, cpuCore.cpp, memoryManager.cpp, process.cpp, processGen.cpp, scheduler.cpp, utils.cpp. No new source files.

Behavior change from MO1: an undeclared operand in ADD/SUBTRACT reads as 0 as before, but is no longer added to the variable list. Output is unchanged.

## 3. Known bugs

| ID | Severity | Bug | Reproduce | Cause / fix idea |
|---|---|---|---|---|
| B-1 | Fixed (not committed) | `screen -s` processes were shut down by a violation. | Config min/max-mem-per-proc 4096. `screen -s s64 64`, wait 1 s, `screen -r s64`. Violated 3 of 3 runs (e.g. `0x554`). | `createProcess` calls `generator.generate`, which builds READ/WRITE addresses for a random size, then overwrites the size with the user's. Fixed: `generate(name, id, memSize = 0)`; `screen -s` passes its size, `scheduler-start` passes nothing (random, as before). Changed `processGen.h`, `processGen.cpp`, `scheduler.cpp`. |
| B-2 | High | Paging slows down the longer the program runs. | 4 frames of 64 B, `scheduler-start`: page-outs per 5 s fell from 3,288 to 1,306 within 45 s (file 3.6 MB). | Eviction appends a line; every page-in scans the whole file. Fix: keep one entry per page (rewrite the file, or keep pages in memory and use the file as a mirror). |
| B-3 | Medium | Program aborts if the backing store is deleted or edited during paging. | Delete `csopesy-backing-store.txt` during `scheduler-start`: `terminate called ... backing-store page is missing or corrupted`. | Uncaught `std::runtime_error` in the scheduler thread. Fixed by B-2's in-memory approach, or by catching it. |
| B-4 | Low | `delays-per-exec` (spec spelling) is not accepted. | Config with `delays-per-exec 0`: initialize fails. | Accept both keys in `config.cpp`. Pre-existing from MO1. |
| B-5 | Low | `screen -s <name>` with no size prints `Unrecognized command.` | | Could print a usage or `Invalid memory allocation.` |
| B-6 | Low | PRINT supports only one `+` (`"a" + x + "b"` is rejected). | | Extend `parsePrint` if needed. |

## 4. Test log

Build: Linux g++ (C++17), no errors or warnings. Not yet rebuilt on Windows MinGW after the last change.

| Date | Test | Result |
|---|---|---|
| 12-05 | Spec `screen -c` sample | Pass: `"Result: 15"`, finished 6/6 |
| 12-05 | Violation: `WRITE 0x900` on 2048 B; `screen -r` | Pass: correct message |
| 12-05 | Bounds on 64 B: `0x3E` ok, `0x3F` violation | Pass |
| 12-05 | `screen -c` errors: 0 or 51 instructions, bad instruction, size 100, missing quotes | Pass: all rejected, 50 accepted |
| 12-05 | Paging integrity: 2 processes × 16 pages on 4 frames, under load | Pass: 18/18 values correct, about 5,800 page-outs |
| 12-05 | Page-crossing uint16 (`0x7F`, `0x3BF`) after eviction | Pass |
| 12-05 | AddressSanitizer + UBSan (sample, paging, page-crossing) | Pass: no reports |
| 12-05 | ThreadSanitizer (same plus MO1 commands) | Pass: no data races |
| 12-05 | MO1 regression vs first commit (memory stubs disabled): gating, `initialize` twice, `screen -r` missing, scheduler-start/stop messages, `screen -ls`, `report-util`, unknown command | Pass: identical output |
| 12-05 | MO1 regression, RR and FCFS: processes finished in 4 s, all lines run, none terminated | Pass: 35 to 37 finished in both builds |
| 12-05 | RR vs FCFS on 1 core (two 50-instruction processes, delay 10) | Pass: RR alternates, FCFS runs A alone |
| 12-05 | `SLEEP 250` then PRINT | Pass |
| 12-05 | `screen -s` with size below min-mem-per-proc | Fail: B-1 (before fix) |
| 12-05 | B-1 fix: generator check, 11 sizes (64 to 65536) × 50 processes, plus scheduler-start path | Pass: 0 of about 48,000 READ/WRITE out of range; random sizes all valid |
| 12-05 | B-1 fix: `screen -s` × 22 (11 sizes × 2), config min/max 4096 | Pass: 22 finished, 0 terminated (before fix: 12 terminated, all sizes below 4096) |
| 12-05 | B-1 fix: MO1 regression, RR/FCFS, SLEEP, `screen -c`, page-crossing, ASan/UBSan | Pass |
| 12-05 | Backing store growth over 45 s | Fail: B-2 |
| 12-05 | Delete backing store mid-run | Fail: B-3 |

**MO1 regression checklist** (rerun after each change): run initialize before and after; `screen -s` then `process-smi` and `exit`; `screen -r` for a missing name; `screen -ls`; `report-util`; scheduler-start, scheduler-stop and both repeated; RR and FCFS with short processes; SLEEP; delay-per-exec.

## 5. Proposed next steps (awaiting approval)

1. Commit the B-1 fix (awaiting approval).
2. Fix B-2 and B-3 together (backing store redesign).
3. Tick counters, then `vmstat` (CMD-7).
4. Main-menu `process-smi` (CMD-6).
5. Accept `delays-per-exec` (B-4).
6. Group decisions on A-1, A-5, A-7, A-10.
7. `README.txt` and PPT.

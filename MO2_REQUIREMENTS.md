# MO2 Requirements

Source: *CSOPESY Major Output: Multitasking OS* (updated Sept 18, 2026), 7 pages. Page numbers below refer to that PDF.
Exact console messages are quoted because the black-box quiz checks them. Everything else is paraphrased.

## 1. Configuration and startup (p. 5 to 6)

| ID | Requirement |
|---|---|
| CFG-1 | `initialize` must be run first. No other command is recognized before it. |
| CFG-2 | `initialize` reads `config.txt`, space-separated `key value` lines. |
| CFG-3 | MO1 keys: `num-cpu` [1, 128], `scheduler` (`fcfs` or `rr`), `quantum-cycles` [1, 2^32], `batch-process-freq` [1, 2^32], `min-ins` [1, 2^32], `max-ins` [1, 2^32], `delays-per-exec` [0, 2^32]. |
| CFG-4 | New keys: `max-overall-mem`, `mem-per-frame`, `min-mem-per-proc`, `max-mem-per-proc`. All are powers of 2 in [2^6, 2^16]. |
| CFG-5 | Frames = `max-overall-mem / mem-per-frame`. Page size = frame size. |
| CFG-6 | A `scheduler-start` process gets memory M rolled between min and max mem-per-proc. Pages P = M / `mem-per-frame`. |

## 2. Commands (p. 2 to 4)

| ID | Requirement |
|---|---|
| CMD-1 | `screen -s <process_name> <process_memory_size>` creates a process with that memory. |
| CMD-2 | Memory size must be a power of 2 in [64, 65536]. Otherwise print "invalid memory allocation". |
| CMD-3 | `screen -c <process_name> <process_memory_size> "<instructions>"` creates a process that runs 1 to 50 semicolon-separated instructions. Otherwise print "invalid command". |
| CMD-4 | `screen -r <name>` for a missing or finished process prints "Process <process name> not found." (MO1). |
| CMD-5 | `screen -r <name>` for a process shut down by a violation prints "Process <process name> shut down due to memory access violation error that occurred at <HH:MM:SS>. <Hex memory address> invalid." |
| CMD-6 | `process-smi` (main menu): summary like nvidia-smi. CPU util, memory usage (used / total), memory util %, list of running processes with memory used. Mockup on p. 4. |
| CMD-7 | `vmstat` (main menu): total, used and free memory (bytes); idle, active and total CPU ticks; pages paged in; pages paged out. Layout like Linux `vmstat -s` (p. 5). |

## 3. Process instructions (p. 3)

| ID | Requirement |
|---|---|
| INS-1 | `READ <var> <address>` reads a uint16 from memory into `var`. Uninitialized memory reads as 0. |
| INS-2 | `WRITE <address> <value>` writes a uint16 to memory. |
| INS-3 | Addresses are hexadecimal, e.g. `0x500`. |
| INS-4 | uint16 values are clamped to [0, 65535] and take 2 bytes. |
| INS-5 | Variables belong to the process, live in its symbol table segment, and are kept until the process finishes. |
| INS-6 | The symbol table segment is 64 bytes (max 32 variables). Declarations beyond that are ignored. |
| INS-7 | An address outside the process's memory space is an access violation. The process is shut down. |
| INS-8 | `scheduler-start` processes also get READ and WRITE instructions. |
| INS-9 | Example from the spec: the `screen -c` sample must print `Result: 15`. |
| INS-10 | Memory and addresses are emulated, not a 1:1 mapping of real RAM. |

## 4. Memory manager (p. 2, 4, 6)

| ID | Requirement |
|---|---|
| MEM-1 | Demand paging: a page is loaded into a frame only when referenced. |
| MEM-2 | Referencing a non-resident page is a page fault. The page is brought in from the backing store. |
| MEM-3 | If no frame is free, a page replacement algorithm picks a victim, which goes to the backing store. |
| MEM-4 | The backing store is the text file `csopesy-backing-store.txt`, which can be opened at any time. |
| MEM-5 | Memory is pre-allocated at startup and limited to N bytes (`max-overall-mem`). |
| MEM-6 | An instruction runs only once its page is resident. Fault handling repeats until a valid page is found, then the instruction is restarted. |
| MEM-7 | Variable declarations also fault if the symbol table segment is not resident. |
| MEM-8 | Memory allocation and page fault handling happen only while the process is on a CPU worker. |

## 5. MO1 features (p. 3)

| ID | Requirement |
|---|---|
| MO1-1 | Everything from MO1 still works: `initialize`, `exit`, `screen -s`, `screen -r`, `screen -ls`, `report-util`, `scheduler-start`, `scheduler-stop`, `process-smi` and `exit` inside a screen, PRINT, DECLARE, ADD, SUBTRACT, SLEEP, FOR, FCFS and RR scheduling, `delays-per-exec`, `batch-process-freq`. |

## 6. Deliverables and assessment (p. 6 to 7)

| ID | Requirement |
|---|---|
| DEL-1 | Black-box quiz under time pressure (Week 13). Only `config.txt` may change; no recompiling during the quiz. |
| DEL-2 | One MP4 video per test case. Some questions need a PowerPoint. |
| DEL-3 | Source code (or GitHub link) with `README.txt`: member names, how to run, file that has `main`. |
| DEL-4 | PPT technical report: command recognition, process representation (memory representation and addressing), scheduler, memory management (demand paging and backing store). |
| DEL-5 | Grading per test case: full points only if it passes with varying inputs; partial if a workaround exists; none otherwise. |

## 7. Ambiguities in the spec and our decisions

| # | Ambiguity | Decision | Status |
|---|---|---|---|
| A-1 | The `screen -c` sample omits the memory size, but the syntax requires it. | Size is optional. If omitted, `max-mem-per-proc` is used. | Decided (by Claude), needs group approval |
| A-2 | Command named "scheduler-test", "scheduler-start" and "scheduler_start" in different places. | `scheduler-start` (MO1 name). | Decided |
| A-3 | Key named both `max-mem-proc` and `max-mem-per-proc`. | `max-mem-per-proc`. | Decided |
| A-4 | Key spelled `delays-per-exec` in the spec; MO1 code reads `delay-per-exec`. | Both accepted. | Decided (B-4 fixed) |
| A-5 | Where the symbol table sits in the address space, and whether WRITE may touch it. | Symbol table is page 0. Variable values are kept in a map, so a WRITE to 0x0 to 0x3F does not change variables. | Decided (by Claude), needs group approval |
| A-6 | A uint16 at an odd address or across a page boundary. | Allowed. Both pages are made resident. | Decided |
| A-7 | Whether a page fault costs CPU ticks. | Currently costs no extra tick: the fault is resolved and the instruction runs in the same tick. | Open |
| A-8 | Replacement algorithm is not named. | FIFO. | Decided |
| A-9 | Meaning of "used memory". | Occupied frames × frame size. | Decided (in MemoryManager::statistics) |
| A-10 | Whether `scheduler-start` processes should sometimes cause violations. | Generated addresses are always inside the process's memory. | Open |
| A-11 | Whether a core busy-waiting a `delays-per-exec` delay is idle or active. | Active: the spec says the process stays in the CPU while busy-waiting. Ticks are counted per core, so total = num-cpu × elapsed ticks. | Decided (by Claude), needs group approval |
| A-12 | Whether "pages paged in" includes a page's first touch (nothing to read from the backing store). | Yes: it counts every page loaded into a frame. "Paged out" counts evictions only, not frames freed when a process ends. | Decided (by Claude), needs group approval |
| A-13 | The `process-smi` mockup shows MiB, but our memory is at most 65,536 bytes. | Bytes, written `B` (e.g. `Memory Usage: 256B / 16384B`), same as `vmstat`. | Decided (group approved) |
| A-14 | What `process-smi` lists as a process's memory. | Its pages currently in frames × frame size, so the list adds up to "Memory Usage". Only processes on a core are listed ("Running processes"), so the list can add up to less when processes waiting in the queue also hold frames. | Decided (group approved) |

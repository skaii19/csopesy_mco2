# MO2 Final Audit

Date: 2026-12-05. Audited commit: `9898a84` ("process smi"). Working copy clean (no uncommitted changes).
Source of requirements: *CSOPESY Major Output: Multitasking OS* (updated Sept 18, 2026), all 7 pages re-read for this audit, including the pictures on pages 1, 2, 4 and 5. MO2 builds on *CSOPESY Major Output: Process Scheduler and CLI* (MO1, updated Oct. 06, 2025), cross-checked in section 4A, including its mockups on pages 3 to 5.

Scope: audit and testing only. No production source file was changed. The only file added to the project is this report.

## 1. How the testing was done

- **Build:** a fresh copy of the committed source (`git archive HEAD`) built with `make` (Linux g++, `-std=c++17 -Wall -Wextra`): 0 errors, 0 warnings. **Not verified on Windows MinGW** (see section 8).
- **Smoke test:** `smoke_test.sh` (new, black box, see section 5). It copies `src/`, `include/` and `Makefile` into a temporary folder, builds, and drives the real executable through stdin. 70 required tests, 3 known-issue tests. Result: **70/70 PASS, exit code 0.** After the MO1 cross-check, a 71st required check (ADD auto-declare) was added: the working copy with the fix passes 71/71; commit `9898a84` fails that one check.
- **Control run:** the same smoke test against an older commit (`39d0d48`, before vmstat, process-smi, the backing-store fix and B-4) gives **20 FAIL, exit code 1**, exactly on the features that commit lacks. So the tests detect regressions.
- **Sanitizers:** the full smoke test built with AddressSanitizer + UndefinedBehaviorSanitizer, and again with ThreadSanitizer: all 69 behavior tests pass, **0 sanitizer reports, 0 data races**. (The 70th test, "no warnings", fails only in those builds because `-O1` makes GCC warn about the ignored return value of `std::system("cls")`; the normal build has no warnings.)
- **MO1 reference:** the first commit (`8b1d7db`) with only its broken MO2 stubs disabled, run side by side with the current build.
- **Deep tests:** a scratch harness that calls the process generator directly, timed `vmstat` sampling, host memory (RSS) measurement, and a 300-command burst under load.
- Project files `config.txt`, `main.exe` and `csopesy-backing-store.txt` were checksummed before and after: unchanged.

Status key: **PASS** tested and passed; **FAIL** tested and failed; **PARTIAL** some behavior works, requirement not fully met; **NOT TESTED** not sufficiently verified; **NEEDS CLARIFICATION** the spec is ambiguous and our behavior is a decision.

## 2. Requirements and status

### 2.1 Configuration and `initialize` (p. 5 to 6)

| ID | Requirement | Status | Test | Result |
|---|---|---|---|---|
| CFG-1 | No command recognized before `initialize` | PASS | `vmstat` before `initialize` | "Run initialize first." |
| CFG-2 | `initialize` reads space-separated `config.txt` | PASS | valid config; missing `config.txt`; `initialize` twice | "Initialization successful."; "Initialization failed ... Failed to open config.txt"; "Already initialized." |
| CFG-3 | MO1 keys and ranges (`num-cpu` [1,128], `scheduler` fcfs/rr, `quantum-cycles`, `batch-process-freq`, `min-ins`, `max-ins` [1,2^32], `delays-per-exec` [0,2^32]) | PASS | `num-cpu 0`, `num-cpu 129`, `scheduler "sjf"`, `quantum-cycles 0`, `min-ins 0`, `delays-per-exec abc`, `delays-per-exec 4294967297` | all rejected with a message |
| CFG-4 | `max-overall-mem`, `mem-per-frame`, `min-mem-per-proc`, `max-mem-per-proc`: power of 2 in [64, 65536] | PASS | 1000, 131072, 32, 4097, key missing (×2), frame > total, min > max | all rejected |
| CFG-5 | Frames = `max-overall-mem / mem-per-frame` | PASS | 256 / 64: `vmstat` shows 256 B used with 4 frames full; at most 4 pages resident | as expected |
| CFG-6 | `scheduler-start` size M rolled between min and max; P = M / frame | PASS | harness: 900 generated processes for 3 ranges | all sizes valid powers of 2 in range (11 distinct for 64..65536). P is rounded up, so a 64 B process with 256 B frames has 1 page (the spec formula gives 0) |

### 2.2 Commands (p. 2 to 5)

| ID | Requirement | Status | Test | Result |
|---|---|---|---|---|
| CMD-1 | `screen -s <name> <size>` creates a process with that memory | PASS | sizes 64, 128, 256, 1024, 4096, 65536 | 6 screens opened; all 6 ran to completion, none terminated |
| CMD-2 | Size outside [64, 65536] or not a power of 2: "invalid memory allocation" | PASS | 63, 100, 131072, `abc` (screen -s); 100 (screen -c) | "Invalid memory allocation." each time (capitalized, with a period) |
| CMD-3 | `screen -c <name> <size> "<instructions>"`, 1 to 50, `;`-separated; else "invalid command" | PASS | 50 accepted; 51, 0, unknown instruction, bad hex, no string rejected; empty pieces skipped; spec sample | as expected; spec sample prints `Result: 15` |
| CMD-4 | `screen -r` missing or finished: "Process <name> not found." | PASS | unknown name; finished process | exact message |
| CMD-5 | `screen -r` after violation: "Process <name> shut down due to memory access violation error that occurred at <HH:MM:SS>. <hex> invalid." | PASS | WRITE 0x3F on 64 B; READ 0xFFFF on 65536 B; WRITE 0x400 on 1024 B | exact format, e.g. `Process b2 shut down due to memory access violation error that occurred at 19:48:33. 0x3F invalid.` |
| CMD-6 | `process-smi`: summary like nvidia-smi, used/available memory, processes and their memory | PASS (decisions A-13, A-14) | idle; 1 process on 4 cores with delay 200 after 1 to 3 WRITEs; 5 times under load | 0% / 0B idle; 25% CPU and 64/128/192 B for the process; listed memory never exceeds "Memory Usage" |
| CMD-6b | Spec p. 2: "the list of processes" | NEEDS CLARIFICATION | | only processes on a core are listed (mockup heading "Running processes") |
| CMD-7 | `vmstat`: total/used/free memory, idle/active/total CPU ticks, pages paged in/out | PASS | 8 fields; exact tick counts (5 instructions: 5 active with delay 0, 17 with delay 3); idle + active = total; hand-traced paging (6 in / 2 out, then 8 in / 4 out) | all exact |
| CMD-7b | Spec p. 2: vmstat shows "active/inactive processes" | NEEDS CLARIFICATION | | not shown; the detailed list on p. 4 to 5 has no process counts |

### 2.3 Instructions and memory access (p. 3)

| ID | Requirement | Status | Test | Result |
|---|---|---|---|---|
| INS-1 | READ: uint16 into a variable; uninitialized reads 0 | PASS | spec example `READ my_var 0x1000` | 0 |
| INS-2 | WRITE: uint16 to an address | PASS | spec example `WRITE 0x2000 42`, `READ my_var_2 0x2000` | 42 |
| INS-3 | Addresses are hexadecimal | PASS | `0x500`, `0x3E`, `0xFFFE`; `0xZZ` rejected | as expected |
| INS-4 | uint16 clamped to [0, 65535], 2 bytes | PASS | `DECLARE 70000`, `65535 + 1`, `0 - 5`; 0x3E valid and 0x3F invalid on 64 B | 65535, 65535, 0; boundary correct |
| INS-5 | Variables are stored in memory (symbol table segment) until the process finishes | PARTIAL (decision A-5) | | the symbol table page (page 0) is paged in for every variable access (MEM-7 passes) and the 32-variable limit is enforced, but the values are kept in a `std::map`, not in the page's bytes. A WRITE to 0x0..0x3F does not change variables |
| INS-6 | Symbol table 64 B, max 32 variables, further declarations ignored | PASS | 33 DECLAREs, then READ into a 34th variable | v32 = 32; v33 and v34 ignored (read as 0) |
| INS-7 | Invalid address: access violation, process shut down | PASS | 3 cases in CMD-5 | process terminated, listed as `Terminated` |
| INS-8 | `scheduler-start` processes include READ and WRITE | PASS | harness: 1.3 million generated instructions | READ and WRITE each about 1/7; 0 out of range |
| INS-8b | Should generated processes sometimes cause violations? | NEEDS CLARIFICATION (A-10) | | they never do: addresses are always inside the process |
| INS-9 | Spec `screen -c` sample | PASS | exact sample text | `Result: 15` |
| INS-10 | Memory is emulated | PASS | design | |

### 2.4 Memory manager, paging and backing store (p. 2, 4, 6)

| ID | Requirement | Status | Test | Result |
|---|---|---|---|---|
| MEM-1 | Demand paging: pages loaded only when referenced | PASS | 1024 B process (16 pages) touching 6 pages | 6 page-ins, not 16 |
| MEM-2 | Page fault brings the page from the backing store | PASS | page bytes edited in the file to 7777 while swapped out | process reads `a=7777`: page-in reads the file |
| MEM-3 | No free frame: replacement picks a victim, written to the backing store | PASS | 6 pages on 4 frames | pages 0 and 1 (oldest, FIFO) appear in the file with the right bytes (4242 as `9210`) |
| MEM-4 | Backing store is `csopesy-backing-store.txt`, accessible at any time | PASS | header present; deleted mid-run; overwritten mid-run | recreated within 0.4 s; garbage replaced; no crash |
| MEM-5 | Memory pre-allocated at startup, limited to N bytes | PASS (emulated memory) | | frame table sized at `initialize`; used memory never exceeds `max-overall-mem`. Host RAM is a separate issue, see R-1 |
| MEM-6 | Instruction runs only once its page is valid; fault handling repeats until it is | PASS (data); NEEDS CLARIFICATION (timing, A-7) | 16 pages on 4 frames; 2-page-spanning uint16 | 16/16 values and page-crossing values correct. A fault costs no extra tick |
| MEM-7 | Declarations fault if the symbol table is not resident | PASS | pages 1 to 4 fill all frames, then DECLARE | 9 in / 1 out (DECLARE paged in page 0); value correct |
| MEM-8 | Allocation and fault handling only while on a CPU worker | PASS | FCFS, 1 core: B queued behind A (delay 300) | B causes no page-in while waiting; 1 more once it runs |
| MEM-9 | Paging under sustained pressure | PASS | `scheduler-start`, 4 frames, 55 s | steady about 10,000 page-outs per 5 s |

### 2.5 Scheduler and MO1 features (p. 3)

| ID | Requirement | Status | Test | Result |
|---|---|---|---|---|
| MO1-1 | MO1 commands unchanged | PASS | gating, `initialize` twice, `screen -r` missing, scheduler-start/stop twice each, `screen -ls`, `report-util`, unknown command | output identical to the MO1 reference |
| MO1-2 | FCFS and RR | PASS | 1 core, two 50-instruction processes, delay 10 | RR alternates (line 14 at 0.3 s), FCFS runs one alone (line 28); both finish 50/50 |
| MO1-3 | Multiple processes and cores | PASS | `scheduler-start` 4 s, RR and FCFS, vs MO1 reference | 35 to 37 finished in both builds; none incomplete or terminated |
| MO1-4 | SLEEP, `delays-per-exec` | PASS | SLEEP 250; delay 3 tick count | off the core while sleeping, finishes after; 17 active ticks |
| MO1-5 | `scheduler-start` / `scheduler-stop` messages, names p01, p02 ... | PASS | | as expected |
| MO1-6 | FOR loops | PARTIAL | | generated processes contain flattened FOR loops (MO1); `screen -c` does not accept FOR (the spec sample does not use it) |
| MO1-7 | MO1 parenthesized syntax, e.g. `DECLARE(x, 5)` | NEEDS CLARIFICATION | | `screen -c` accepts only the space syntax used by the MO2 sample; `DECLARE(x, 5)` is "invalid command" |
| CON-1 | Thread safety | PASS | full smoke test under ThreadSanitizer | 0 data races |
| CON-2 | No deadlock, console responsive under load | PASS | 300 commands (vmstat, process-smi, screen -ls, report-util) during full-speed `scheduler-start` | 300/300 answered in about 20 ms; `exit` returns 0 |

### 2.6 Submission (p. 6 to 7)

| ID | Requirement | Status | Result |
|---|---|---|---|
| DEL-1 | Quiz without recompiling: behavior set by `config.txt` only | PASS | every tested behavior is configured through `config.txt` |
| DEL-3 | Source + `README.txt` with names, how to run, file containing `main` | **FAIL** | no `README.txt` exists (never in git history). `main` is in `src/main.cpp`. Build steps exist only in `PROJECT_CONTEXT.md` |
| DEL-4 | PPT: command recognition, process and memory representation, scheduler, demand paging and backing store | NOT TESTED | not in the project folder; `PROJECT_CONTEXT.md` ("Architecture", "Backing store") has material for it |
| DEL-5 | Windows build | NOT TESTED by this audit | the audited commit was not built with MinGW here |

## 3. Previously identified bugs

| Bug | Original scenario reproduced | Result | Status |
|---|---|---|---|
| B-1 `screen -s` processes terminated | min/max-mem-per-proc 4096, `screen -s` with 11 sizes × 2 | 22 finished, 0 terminated (originally 12 terminated) | **Fixed** |
| B-2 paging slows down over time | 4 frames, `scheduler-start`, 55 s, measured with `vmstat` | 9,982 to 10,306 page-outs per 5 s, flat (originally 3,288 falling to 1,306) | **Fixed** |
| B-3 crash when the backing store is deleted | delete, overwrite and append mid-run | no crash, file repaired | **Fixed** |
| B-4 `delays-per-exec` rejected | config with the spec spelling | accepted, and the value is used (17 ticks) | **Fixed** |
| B-5 `screen -s <name>` without size | `screen -s nosize` | "Unrecognized command." | **Closed by group decision**: MO2 requires the size, so the MO1 form is not supported |
| B-6 PRINT with more than one `+` | `PRINT("a" + x + "b")` | "Invalid command" | **Not a requirement**: MO1 p. 2 says the msg "can print 1 variable" |

## 4. New findings from this audit

| ID | Severity | Finding | Evidence |
|---|---|---|---|
| R-1 | **High (risk)** | Host RAM grows without limit during `scheduler-start`. **The committed config is exactly the MO1 spec's sample config (MO1 p. 5), so a test case may well use it.** Each generated process keeps its whole instruction list, and with `batch-process-freq 1` about 1,000 processes are created per second. With the committed `config.txt` (`min-ins 1000`, `max-ins 2000`) the emulator used 1.7 GB after 5 s and 3.1 GB after 10 s, then was killed by the out-of-memory killer (VM with 3.9 GB RAM). Pre-existing from MO1 (MO1 reference: 1.3 GB at 5 s, 2.4 GB at 10 s); MO2 made it about 25% worse because `sizeof(Instruction)` grew from 144 to 184 bytes. A quiz case with a long `scheduler-start`, `batch-process-freq 1` and large `min-ins` could crash the emulator. | RSS sampling, section 1 |
| R-2 | Low | `MO2_PROGRESS.md` still says "not committed" for CMD-6, CMD-7, B-2, B-3 and B-4, which are all committed. | lines 18, 19, 73 to 75 |
| R-3 | Low | The header still says "Last updated: 11-04-2026". | `console.cpp` |
| R-4 | Info | Messages are capitalized and end with a period ("Invalid memory allocation.", "Invalid command. (...)"); the spec quotes them in lowercase. | |

## 4A. Cross-check with the MO1 specification

MO2 p. 3 requires all MO1 features. Each MO1 requirement was checked against the current build.

| MO1 requirement (page) | Status | Evidence |
|---|---|---|
| `initialize` before any command except `exit` (p. 2) | PASS | `vmstat` before `initialize`: "Run initialize first."; `exit` before `initialize`: exits with code 0 |
| `exit`, `screen`, `scheduler-start`, `scheduler-stop`, `report-util` (p. 2) | PASS | smoke test sections 1 to 2 and MO1 reference comparison |
| `screen -s` and `screen -ls` (p. 2) | PASS | MO2 adds the required size to `screen -s` |
| PRINT prints 1 variable, e.g. `PRINT("Value from: " +x)` (p. 2) | PASS | `PRINT("x=" + x)` works; B-6 (more than one `+`) is therefore not a requirement |
| Default PRINT message "Hello world from <process_name>!" (p. 3) | PASS | generated processes; screen mockup format matches |
| DECLARE, ADD, SUBTRACT, SLEEP (uint8), FOR nested up to 3 (p. 2 to 3) | PASS for generated processes | harness: all 7 types generated; FOR flattened with max depth 3 (MO1 code, unchanged) |
| ADD/SUBTRACT: undeclared variables are automatically declared with 0 (p. 2) | PASS (fixed after the audit, not committed) | at commit `9898a84` only var1 was declared. Now var1, var2 and var3 are, each taking a symbol table slot. Tested: `ADD x y 3` gives x=3, y=0; 30 DECLAREs, `ADD v31 u1 u2`, `DECLARE w 5` gives w=0 (ignored, as MO1 + MO2 require); 31 DECLAREs, `ADD t u1 5` gives t=5; target as 33rd variable is ignored. New smoke check fails on `9898a84` (w=5) and passes now |
| uint16 clamped to [0, 65535] (p. 3) | PASS | smoke test |
| Instructions are pre-determined, randomized via `scheduler-start` (p. 2) | PASS | MO2 adds `screen -c` for user-defined ones |
| `process-smi` inside a screen: name, ID, logs, current line, lines of code; "Finished!" when done (p. 3) | PASS | layout matches the mockup (lines 162 to 198) |
| `screen -r`: "Process <name> not found." if missing or finished (p. 4), plus the MO2 violation message (MO2 p. 4) | PASS | re-verified after the ADD fix, exact lines: `Process ghost not found.` (never existed), `Process done not found.` (finished), `Process bad shut down due to memory access violation error that occurred at 20:11:03. 0x500 invalid.` |
| `report-util` reports all finished and running processes (p. 4) | PASS | violated processes are also listed (as `Terminated`) |
| `scheduler-start` every X ticks, names p01, p02, ..., p1240 (p. 4) | PASS | smoke test |
| `screen -ls` / `report-util` layout, `csopesy-log.txt`, "Report generated at ...!" (p. 4) | PASS | matches the mockup (lines 37 to 57) |
| Scheduler runs as long as the console is alive (p. 5) | PASS | |
| CPU tick is an integer counter of frame passes (p. 5) | PASS | |
| config parameters and ranges (p. 5) | PASS | see 4B |
| Sample config uses `delay-per-exec`; the table says `delays-per-exec` (p. 5) | PASS | both accepted (B-4) |
| Black box quiz, only `config.txt` changes, no recompiling (p. 5) | PASS | see 4B |
| README.txt with names, how to run, entry file (p. 6) | **FAIL** | missing (same as MO2) |
| PPT: command recognition, console UI, command interpreter, process representation, scheduler (p. 6) | NOT TESTED | MO2 adds memory representation and demand paging |

## 4B. config.txt variations (test cases change config.txt)

Each variation ran `initialize` and the spec `screen -c` sample (size 2048). The extreme values also ran `scheduler-start` for 2 s, then `vmstat`, `process-smi`, `screen -ls` and `exit`.

**Formatting**

| Variation | Result |
|---|---|
| MO1 sample config + 4 memory keys | PASS |
| Windows CRLF line endings, no final newline, blank lines, keys in any order, tabs, several spaces, leading or trailing spaces | PASS (all) |
| `scheduler rr` without quotes, `"fcfs"` | PASS |
| `delays-per-exec` or `delay-per-exec` | PASS |
| Duplicate key (last one wins), unknown extra key (ignored) | PASS |
| `scheduler "RR"` (uppercase) | **Rejected**: "scheduler must either be "rr" or "fcfs"". The spec writes it lowercase |
| File saved as UTF-8 **with BOM** | **FAIL**: the invisible BOM sticks to the first key, so `initialize` fails ("num-cpu ... key is missing"). Pre-existing from MO1. Save `config.txt` as plain UTF-8 or ANSI |

**Extreme valid values**: all exit with code 0, the sample prints `Result: 15` (except where noted), and `vmstat` is consistent (used + free = total, idle + active = total, total ticks a multiple of `num-cpu`).

| Config | vmstat after 2 s of scheduler-start | process-smi |
|---|---|---|
| 1 frame: `max-overall-mem 64`, `mem-per-frame 64` | 64 / 64 B used, 3,778 in / 3,730 out | 64B / 64B |
| 1 frame of 65536 B | 65536 / 65536 B, 3,056 / 3,014 | consistent |
| frame 65536 B, processes 64 B | 65536 / 65536 B, 3,177 / 3,145 | consistent |
| everything 65536 B | 16,256 / 65,536 B | consistent |
| `num-cpu 128` | 307,200 total ticks (128 × 2,400) | consistent |
| `num-cpu 1`, FCFS | 2,400 total ticks | consistent |
| `quantum-cycles 4294967296` | normal | consistent |
| `batch-process-freq 4294967296` | no process generated | 0B used |
| `min-ins = max-ins = 1` | 1,979 processes listed, all finished | consistent |
| `delays-per-exec 4294967296` | the sample cannot finish (expected); no hang, `exit` works | consistent |
| `min-mem-per-proc = max-mem-per-proc = 64` | 4096 / 4096 B | consistent |

**Heavy default config**: the MO1 sample config (`batch-process-freq 1`, `min-ins 1000`, `max-ins 2000`) is the R-1 case: the emulator runs out of RAM after a few seconds to minutes depending on the machine.

## 5. Smoke test

There was no smoke test in the project, so one was written for this audit. It is **not** in the project folder yet (waiting for your approval; it would add a new file).

What it does:
- Builds the actual project from your `src/`, `include/` and `Makefile`, in a temporary folder.
- Runs the real executable and checks its output; no test checks only that a file or function exists.
- Prints PASS, FAIL or KNOWN for each test; returns a nonzero exit code if any required test fails (verified with the control run on `39d0d48`).
- Never writes to the project folder: every run has its own temporary `config.txt` and backing store, and the temporary folder is deleted at the end.
- Needs bash, make, g++, `timeout` and python3 or perl (Git Bash on Windows has these except possibly python3; perl is used as a fallback). About 25 s.

Two first-run failures were bugs in the test, not the program, and were fixed in the test only: a 2-second wait that was too short for generated processes with long SLEEPs, and an off-by-2 offset when editing the backing store. Known-issue checks were also tightened so they cannot pass when `initialize` fails.

## 6. Remaining failures and limitations

1. **`README.txt` missing** (DEL-3): required deliverable.
2. **R-1 host memory growth**: can crash the emulator during long `scheduler-start` runs with large instruction counts, including the MO1 sample config.
3. `config.txt` saved with a UTF-8 BOM fails `initialize` (pre-existing from MO1); `"RR"` in uppercase is rejected.
4. INS-5 partial: variable values are not stored in the symbol table bytes.
5. `screen -c` does not accept FOR or the MO1 parenthesized syntax.

## 7. Unverified requirements

- Windows MinGW build of commit `9898a84` and behavior on Windows (`cls`, backing store open while running, `std::filesystem`).
- Deleting the backing store on Windows while the emulator runs (Windows will probably refuse, because the file is open).
- PPT content.
- Group decisions A-1, A-5, A-7, A-10, A-11, A-12 (A-13 and A-14 were approved).

## 8. Submission readiness and manual checks

**Overall assessment: READY AFTER MINOR FIXES.**
All functional MO2 requirements that could be tested pass, every fixed bug was reproduced and confirmed fixed, and MO1 behavior is unchanged. It is not "ready for submission" because `README.txt` is missing, the PPT and the Windows build are unverified, and R-1 is a real crash risk that the group should decide on before the quiz.

Manual checks for you:
1. Build commit `9898a84` with `mingw32-make` on Windows: no errors, no warnings.
2. On Windows, run: `initialize`, the spec `screen -c` sample (expect `Result: 15`), `screen -c v 64 "WRITE 0x3F 9"` + `exit` + `screen -r v` (violation message), `vmstat`, `process-smi`.
3. Open `csopesy-backing-store.txt` in Notepad while `scheduler-start` runs: it should open and show `PID ... DATA` / `FREE` lines.
4. Write `README.txt`: member names, how to build and run, `src/main.cpp` as the entry file.
5. Prepare the PPT (sections listed in DEL-4).
6. Decide on R-1. The MO1 sample config is the worst case: run it with `scheduler-start` on the quiz laptop and watch Task Manager memory to see how long it lasts.
6a. When editing `config.txt` during the quiz, save it as plain UTF-8 (no BOM) or ANSI, and keep `rr` / `fcfs` lowercase.
7. Decide on A-1, A-5, A-7, A-10, A-11, A-12.
9. Commit the ADD/SUBTRACT auto-declare fix (`src/process.cpp`) after `mingw32-make`.
8. Update the stale "not committed" lines in `MO2_PROGRESS.md` and the header date.

## Appendix: smoke test output (commit 9898a84)

```
PASS   build: compiles
PASS   build: no warnings
== initialization and config
PASS   command before initialize is refused
PASS   initialize succeeds
PASS   second initialize is refused
PASS   exit returns 0
PASS   missing config.txt fails initialize
PASS   invalid config [num-cpu 0] fails initialize
PASS   invalid config [num-cpu 129] fails initialize
PASS   invalid config [scheduler "sjf"] fails initialize
PASS   invalid config [quantum-cycles 0] fails initialize
PASS   invalid config [min-ins 0] fails initialize
PASS   invalid config [max-overall-mem 1000] fails initialize
PASS   invalid config [max-overall-mem 131072] fails initialize
PASS   invalid config [mem-per-frame 32] fails initialize
PASS   invalid config [min-mem-per-proc 4097] fails initialize
PASS   invalid config [delays-per-exec abc] fails initialize
PASS   invalid config [-max-overall-mem] fails initialize
PASS   invalid config [-mem-per-frame] fails initialize
PASS   mem-per-frame > max-overall-mem fails initialize
PASS   min-mem-per-proc > max-mem-per-proc fails initialize
PASS   MO1 spelling delay-per-exec accepted (B-4)
== screen -s / screen -r / screen -ls / report-util
PASS   screen -s accepts powers of 2 from 64 to 65536
PASS   screen -s rejects 63, 100, 131072, abc with invalid memory allocation
PASS   screen -s duplicate name refused
PASS   screen -r unknown name: not found
PASS   screen -r finished process: not found
PASS   screen -s processes run to completion, none terminated (B-1)
PASS   report-util writes csopesy-log.txt
KNOWN  B-5: screen -s without a size gives a usage or memory message
         -> prints "Unrecognized command."
== screen -c and instructions
PASS   spec sample (no size given) prints Result: 15
PASS   screen -c accepts 50 instructions
PASS   screen -c rejects 51 and 0 instructions with invalid command
PASS   screen -c rejects an unknown instruction and a bad hex address
PASS   screen -c rejects size 100
PASS   screen -c without instruction string: invalid command
PASS   screen -c skips empty pieces (2 instructions)
KNOWN  B-6: PRINT with more than one + is accepted
         -> rejected as invalid command
KNOWN  MO1-style DECLARE(x, 5) syntax in screen -c
         -> rejected (only space syntax from the MO2 sample is supported)
== memory: READ/WRITE, uint16, symbol table, boundaries, violations
PASS   READ of uninitialized memory returns 0 (spec 0x1000 example)
PASS   WRITE then READ returns 42 (spec 0x2000 example)
PASS   uint16 clamp: DECLARE 70000, 65535+1, 0-5
PASS   symbol table holds 32 variables; the 33rd declaration is ignored
PASS   64 B process: last valid uint16 address 0x3E works
PASS   65536 B process: 0xFFFE works
PASS   violation message exact format (WRITE 0x3F on 64 B)
PASS   READ 0xFFFF on 65536 B and WRITE 0x400 on 1024 B are violations
PASS   screen -ls shows violated processes as Terminated
== demand paging and backing store (4 frames of 64 B)
PASS   16 pages on 4 frames: every value survives page-out and page-in
PASS   paging happened (page-outs > 0)
PASS   backing store file exists with header
PASS   vmstat while sleeping: 256 B used, 0 free, 6 in, 2 out
PASS   vmstat after finish: 0 B used, 8 in, 4 out, 11 active ticks
PASS   evicted pages appear in the backing store with correct bytes (4242 -> 9210)
PASS   page-in reads the file: bytes edited to 7777 are read back
PASS   slots are freed when the process ends
PASS   backing store deleted mid-run: recreated, no crash (B-3)
PASS   backing store overwritten mid-run: repaired
== monitoring: vmstat and process-smi
PASS   vmstat active ticks exact for 5 instructions, delay 0 (expect 5)
PASS   vmstat idle + active = total, total multiple of num-cpu (delay 0)
PASS   vmstat active ticks exact for 5 instructions, delay 3 (expect 17)
PASS   vmstat idle + active = total, total multiple of num-cpu (delay 3)
PASS   vmstat prints all 8 fields
PASS   process-smi idle: 0% CPU, 0B used
PASS   process-smi with 1 process on 4 cores: 25% CPU, process listed with its memory
PASS   process-smi header matches the mockup
== scheduler (MO1 regression)
PASS   rr: both processes finish 50/50
PASS   fcfs: both processes finish 50/50
PASS   RR alternates and FCFS runs one at a time (line after 0.3 s: RR < 20 <= FCFS)
PASS   SLEEP takes the process off the core and it finishes later
PASS   scheduler-start/stop messages
PASS   generated processes run all their lines; none terminated
PASS   process names p01, p02, ...

REQUIRED: 70 passed, 0 failed.   KNOWN issues: 3 open, 0 now passing.
exit code: 0
```

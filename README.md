# os-concepts-cpp

[![CI](https://github.com/Dhairya233/os-concepts-cpp/actions/workflows/ci.yml/badge.svg)](https://github.com/Dhairya233/os-concepts-cpp/actions/workflows/ci.yml)
[![CodeQL](https://github.com/Dhairya233/os-concepts-cpp/actions/workflows/codeql.yml/badge.svg)](https://github.com/Dhairya233/os-concepts-cpp/actions/workflows/codeql.yml)
[![C++17](https://img.shields.io/badge/C%2B%2B-17-00599C?logo=c%2B%2B&logoColor=white)](https://en.cppreference.com/w/cpp/17)
[![Header only](https://img.shields.io/badge/header--only-no%20dependencies-brightgreen)](include)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)

I wrote three operating-system ideas from scratch in C++17 and checked them with tests: **CPU scheduling**, **page replacement** and **deadlock avoidance (Banker's algorithm)**. Header-only, no libraries.

<p align="center">
  <img src="docs/demo.svg" alt="Terminal recording: the test run, Gantt charts for six scheduling policies, the paging table and the Banker's algorithm" width="896">
</p>

<p align="center"><sub>Recorded from the real program by <code>python3 scripts/record_demo.py</code>.</sub></p>

<p align="center">
  <a href="docs/walkthrough.mp4"><img src="docs/video-thumbnail.png" alt="Video walkthrough: click to play" width="640"></a>
  <br><sub>Click to play my one-minute video walkthrough (with music and sound effects).</sub>
</p>


## Contents

- [Why I built it](#why-i-built-it)
- [What is in it](#what-is-in-it)
- [Quick start](#quick-start)
- [How it works](#how-it-works)
- [Testing and quality](#testing-and-quality)
- [Project structure](#project-structure)
- [Concepts](#concepts)
- [Limitations](#limitations)

## Why I built it

To understand the classic operating-system algorithms by implementing them, not just reading about them. The tests use textbook examples with known answers, plus randomised checks that compare the code against mathematical properties and against brute force.

## What is in it

| Part | File | What it does |
| --- | --- | --- |
| CPU scheduling | [`include/scheduler.hpp`](include/scheduler.hpp) | FCFS, SJF, SRTF, Priority (non-preemptive and preemptive) and Round Robin. One tick-by-tick engine runs every policy; policies only differ in "who runs next". Output: Gantt chart, waiting, turnaround and response time. |
| Page replacement | [`include/paging.hpp`](include/paging.hpp) | FIFO, LRU and Optimal. Shows **Belady's anomaly** (FIFO: 9 faults with 3 frames, 10 with 4). |
| Deadlock avoidance | [`include/banker.hpp`](include/banker.hpp) | Safety check (finds a safe sequence) and request granting only if the state stays safe. |

## Quick start

You need `make` and a C++17 compiler: **GCC 7+** or **Clang 5+** (on Windows use WSL or MSYS2; very old MinGW compilers do not support C++17).

```bash
make test        # build and run the tests
make run         # the full demo: every schedule, the paging table and the Banker's example
./build/os_demo gantt      # just the Gantt charts and the comparison table
./build/os_demo paging     # also: schedule | banker | all
make check       # everything CI runs: tests, demo smoke test, sanitizers, static analysis
```

Use it as a library: include the header you need and call the function.

```cpp
#include "scheduler.hpp"

std::vector<os::Process> procs = {{1, 0, 8, 2}, {2, 1, 4, 1}};   // id, arrival, burst, priority
os::Result r = os::simulate(procs, os::Policy::SRTF);
// r.gantt, r.per_process (completion, turnaround, waiting, response), r.avg_waiting ...
```

Bad input throws `std::invalid_argument` (see [Testing and quality](#testing-and-quality)).

## How it works

### Scheduling: one engine, six policies

```mermaid
flowchart TD
    A["tick t: admit processes that have arrived"] --> B{"someone ready?"}
    B -- no --> I["idle: jump straight to the next arrival"] --> A
    B -- yes --> C["policy picks who runs<br/>(FCFS, SJF, SRTF, priority or round robin)"]
    C --> D["run that process for one tick<br/>and extend the Gantt chart"]
    D --> E{"finished?"}
    E -- yes --> F["record completion time"] --> A
    E -- no --> G{"quantum used up<br/>(Round Robin)?"}
    G -- yes --> H["back of the queue"] --> A
    G -- no --> A
```

Results for the demo workload (`P1 0 8 2 | P2 1 4 1 | P3 2 9 3 | P4 3 5 2`, round robin quantum 3):

| Policy | Avg waiting | Avg turnaround | Avg response |
| --- | ---: | ---: | ---: |
| FCFS | 8.75 | 15.25 | 8.75 |
| SJF (non-preemptive) | 7.75 | 14.25 | 7.75 |
| **SRTF (preemptive SJF)** | **6.50** | **13.00** | 4.25 |
| Priority (non-preemptive) | 7.75 | 14.25 | 7.75 |
| Priority (preemptive) | 7.00 | 13.50 | 6.00 |
| Round Robin | 13.50 | 20.00 | **3.00** |

SRTF wins on waiting time (it is provably optimal), Round Robin wins on response time but pays for it in waiting time. That trade-off is the whole point of the quantum.

### Page replacement

| Frames | FIFO | LRU | Optimal |
| ---: | ---: | ---: | ---: |
| 1 | 12 | 12 | 12 |
| 2 | 12 | 12 | 9 |
| 3 | **9** | 10 | 7 |
| 4 | **10** | 8 | 6 |
| 5 | 5 | 5 | 5 |

For the reference string `1 2 3 4 1 2 5 1 2 3 4 5`, FIFO gets **worse** when going from 3 to 4 frames (Belady's anomaly). LRU and Optimal never do, because they are *stack algorithms*: the pages kept with *n* frames are always a subset of those kept with *n + 1*.

### Banker's algorithm

```mermaid
flowchart LR
    R["process asks for resources"] --> V{"within its declared maximum<br/>and currently available?"}
    V -- no --> N["denied: wait or error"]
    V -- yes --> T["pretend to grant it"] --> S{"is there still a safe sequence?<br/>(an order in which everyone can finish)"}
    S -- yes --> G["granted"]
    S -- no --> U["denied: would be unsafe, roll back"]
```

An *unsafe* state is not yet a deadlock, but the system can no longer guarantee that it will avoid one. The Banker's algorithm never lets the system enter one.

## Testing and quality

```bash
make test        # about 520,000 checks in a second
make smoke       # every mode of the demo program runs and prints what this README says
make sanitize    # the tests again under AddressSanitizer and UndefinedBehaviorSanitizer
make analyze     # cppcheck static analysis
```

**What the tests check**

- Known textbook answers (SRTF average waiting time 6.5, Round Robin q = 4 waiting times 6, 4 and 7, the Banker's safe sequence `P1 P3 P4 P0 P2`).
- Invariants that must hold for **every policy on 1,500 random workloads**: the Gantt chart is one unbroken timeline, every process gets exactly its burst time, the metrics match their definitions, non-preemptive policies run each process in one piece, FCFS finishes in arrival order, and **nothing beats SRTF on average waiting time**.
- Paging on 1,500 random reference strings: faults are bounded by the number of distinct pages and by the string length, Optimal is never worse than FIFO or LRU, LRU and Optimal never get worse with more frames, and when everything fits only the first touches fault.
- Banker's on 3,000 random systems: the algorithm's answer is compared with a **brute-force search over every possible ordering**, every returned sequence is replayed to prove it works, granted requests leave a safe state and refused requests change nothing.
- The random tests use fixed seeds, so any failure is reproducible.

I also checked that the tests can fail: deliberately planting five bugs (skipping the availability check, granting without a safety check, evicting the wrong page, ignoring remaining time in SRTF, a wrong waiting-time formula) made them fail every time.

**Safety and input validation.** When I reviewed my code for edge cases I found real problems, each now fixed and covered by a test:

| Problem | Effect before | Now |
| --- | --- | --- |
| A process with burst time 0 or negative | the simulation looped forever | `std::invalid_argument` |
| Zero or negative Round Robin quantum | wrong schedules | `std::invalid_argument` |
| Duplicate or negative process ids, negative arrival | wrong results | `std::invalid_argument` |
| A process arriving at time 1,000,000,000 | a billion idle ticks | the idle gap is skipped in one step |
| Page replacement with 0 frames | pop from an empty queue (undefined behaviour) | `std::invalid_argument` |
| Negative Banker's request | silently *added* resources to the system | `std::invalid_argument` |
| Unknown process, wrong-sized request, inconsistent tables | out-of-bounds access | `std::invalid_argument` |

**Build quality.** CI builds with **both GCC and Clang** using `-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror`, runs the tests under AddressSanitizer and UndefinedBehaviorSanitizer, runs cppcheck, and scans the code with CodeQL.

## Project structure

```
include/
  scheduler.hpp   Process, Policy, simulate(): the tick engine and all six policies
  paging.hpp      fifo_faults, lru_faults, optimal_faults
  banker.hpp      BankerState, safe_sequence, request_resources
src/main.cpp      demo program (all | gantt | schedule | paging | banker)
tests/test_all.cpp
scripts/record_demo.py   regenerates docs/demo.svg from the real program
docs/demo.svg
Makefile                 test, run, smoke, sanitize, analyze, check
.github/                 CI (GCC and Clang), CodeQL, Dependabot
```

## Concepts

Why SRTF minimises waiting time but can starve long jobs, what the convoy effect is (FCFS in the demo: short P2 waits behind the 8-tick P1), why a quantum that is too small wastes time on context switches, what Belady's anomaly means and why LRU does not suffer from it, why Optimal cannot be implemented in a real OS (it needs the future), and the difference between an unsafe state and a deadlock.

## Limitations

These are simulations: I treat time as whole ticks, ignore context-switch cost and I/O, and nothing touches a real scheduler. I cap bursts at 1,000,000 ticks because the engine advances one tick at a time while a process runs.

## Development timeline

| Date | Milestone |
| --- | --- |
| 30 Oct 2026 | Scheduler, page replacement and Banker's algorithm |
| 31 Oct 2026 | Demo program, Makefile and tests |
| 2 Nov 2026 | Documentation, CI, security policy and demo recording |

## License

[MIT](LICENSE)

# Verification evidence

Actual local execution date: **2026-12-02**. Platform: **Darwin arm64**.
Compiler: **Apple clang version 21.0.0 (clang-2100.3.34.2)**. Integration runtime:
**Python 3.10.11**. Final checks ran from the cleaned build tree;
[verification.json](verification.json) stores machine-readable measured totals.

| Command | Actual local result |
| --- | --- |
| `make all` | PASS — optimized C17 with `-Wall -Wextra -Wpedantic -Werror` |
| `make debug` | PASS — separate `-O0 -g3` build |
| `make test` | PASS — 10 C cases, 364,234 assertions, 17 executable integration cases |
| `make asan` | PASS — the same C and executable suites with AddressSanitizer |
| `make ubsan` | PASS — the same suites with nonrecovering UndefinedBehaviorSanitizer |
| `make coverage` | PASS — LLVM profiles from the harness and actual executable |
| `make demo` | PASS — captured FCFS, SJF and RR schedules with actual metrics |

Assertions are checks inside named cases, not independent test cases. The
randomized case performs **600 seeded simulations** against an independent
unit-tick reference. Repeated sanitizer and coverage executions do not increase
the number of unique cases.

## Measured line and branch coverage

Coverage excludes `tests/` code and measures actual source execution:

| Scope | Lines | Branch outcomes | Functions |
| --- | --- | --- | --- |
| `src/scheduler.c` | 209/209 (100.00%) | 189/208 (90.87%) | 13/13 (100%) |
| `src/main.c` | 149/155 (96.13%) | 111/134 (82.84%) | 9/9 (100%) |
| Total | **358/364 (98.35%)** | **300/342 (87.72%)** | **22/22 (100%)** |

Remaining outcomes include defensive queue/capacity guards and CLI system/I/O
failure branches. No arbitrary percentage threshold was used. Complete local
logs remain in ignored `build/release-evidence/`; LLVM text/JSON artifacts are in
`build/coverage/`. Linux CI uploads its own text coverage report, whose exact
denominators may differ with the compiler.

## Test scope

The C cases verify hand-calculated FCFS/SJF/RR schedules and every job metric,
unsorted input, initial/intermediate idle intervals, stable arrival/input ties,
nonpreemptive SJF behavior, RR exact-boundary arrivals before requeue, and quantum
boundaries. They cover invalid workloads, duplicate/invalid IDs, empty/oversized
job sets, zero bursts, inappropriate quanta, checked total/time overflow, parsing,
64 simultaneous jobs and ready-ring wraparound.

Boundary cases verify exactly 100,000 RR dispatches succeed while those dispatches
plus an initial idle interval exceed the total interval limit and leave the
caller result unchanged. A test-only malloc wrapper injects output-allocation
failure without adding production control paths. Tests verify input preservation,
failure rollback and destruction.

The seeded tick reference is deliberately different from the event-driven
implementation. Tests compare expanded CPU timelines, per-job metrics and
conservation relationships across all three algorithms. This establishes bounded
reference agreement, not a universal proof of scheduling correctness.

The 17 executable tests cover all algorithms, metrics, idle utilization, stable
ties, real demo output, deterministic repeated execution, unchanged fixture
bytes, stdin, final EOF without newline, invalid options/quanta/manifests, file
errors, string/job/line/event/time bounds and control-byte rejection. A live-pipe
test keeps stdin open after writing 129 bytes without a newline and verifies
prompt rejection instead of waiting for EOF. Named directory, symlink and FIFO
fixtures are also rejected without blocking or changing their bytes.

The C harness has a 30-second subprocess deadline; CLI subprocesses normally use
five seconds, with the open-stdin regression using a focused three-second wait.
All fixtures are synthetic and confined to owned scratch directories. No real
process scheduling, privilege changes or unrelated-process inspection occurs.

## Sanitizers, portability and limits

Separate ASan and UBSan configurations completed both suites without sanitizer
diagnostics. Passing those exercised paths does not establish that every possible
defect is absent. The simulation is single-threaded; TSan is not applicable.
There are no third-party C runtime packages to vulnerability-audit, and no such
audit is fabricated.

Apple's SDK hides `O_NOFOLLOW` behind its feature-test extension when strict
POSIX names are selected. The source enables `_DARWIN_C_SOURCE` only on Apple
platforms to support the regular-manifest guard. No global compiler settings
were changed. Ordinary stdin can wait for valid input; oversized/forbidden input
is rejected immediately. Floating summaries are rounded while integer metrics
remain exact.

The checked-in workflow targets a clean Ubuntu 24.04 checkout and repeats
normal/debug builds, both suites, separate sanitizers, coverage and demo. Local
macOS success is recorded separately from the final published SHA and matching
successful Linux CI, which the publication checkpoint verifies. Hosted macOS CI
is not claimed.

## Learning status

Personal documentation review, source walkthrough and independent change remain
pending. The SRTF challenge remains unimplemented.

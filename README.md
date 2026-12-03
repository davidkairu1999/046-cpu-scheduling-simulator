# 046 — CPU Scheduling Simulator

A deterministic C17 simulation of First Come, First Served (FCFS), nonpreemptive
Shortest Job First (SJF), and Round Robin (RR). It produces chronological Gantt
intervals, per-job metrics, averages and CPU utilization for bounded synthetic
workloads. It never changes operating-system scheduling or runs workload jobs as
real processes.

## Build and run

Requirements: Clang or GCC, Make and Python 3 for integration/coverage tooling.
The runtime uses C/POSIX libraries only.

```sh
make
./build/sched-sim --demo
./build/sched-sim --help
printf 'A 0 5\nB 1 3\nC 2 1\n' | ./build/sched-sim rr - 2
./build/sched-sim fcfs path/to/owned-workload.txt
./build/sched-sim sjf path/to/owned-workload.txt
./build/sched-sim rr path/to/owned-workload.txt 2
make debug
make test
make asan
make ubsan
make coverage
```

Named manifests must be owned synthetic regular files; named symlinks and special
files are refused. `FILE -` explicitly reads standard input and can wait while
valid input remains open. Oversized or invalid lines are rejected immediately,
without waiting for a newline. Normal, debug, ASan,
UBSan and LLVM coverage outputs live in separate build directories. `make CC=gcc`
selects GCC for ordinary builds; coverage explicitly uses Clang and matching LLVM
tools. `make clean` removes generated `build/` outputs. Linux clean-checkout CI
and supported local macOS verification are recorded separately.

## Workload and deterministic rules

Each nonblank manifest line contains exactly `ID ARRIVAL BURST`, separated by
spaces or tabs. IDs are unique, case-sensitive, 1–16 ASCII letters/digits/`_`/`-`.
Arrival is an unsigned 64-bit integer; burst is a positive unsigned 64-bit integer.
Time units are abstract and must be consistent throughout the workload. Comments,
sign prefixes and additional fields are rejected. CRLF is accepted. EOF does not
require a final newline.

Limits: 64 jobs, 128 bytes per line, 256 manifest lines including blanks, and
100,000 output intervals. Arithmetic that cannot fit in `uint64_t` is rejected.
RR requires a positive quantum; FCFS/SJF accept no quantum argument. All input
must validate before any schedule is printed.

| Algorithm | Selection rule |
| --- | --- |
| FCFS | Earliest arrival; input order breaks simultaneous-arrival ties |
| SJF | Shortest complete burst among ready jobs; then arrival, then input order |
| RR | Stable FIFO ready queue and fixed quantum; arrivals through a slice endpoint enter before the running job is requeued |

Simulation starts at time zero. When nothing is ready, it emits an IDLE interval
and jumps directly to the next arrival. RR emits one interval per dispatch even
when consecutive intervals belong to the same job. Context switches have zero
simulated cost; jobs have one CPU burst and no I/O.

## Output and metrics

Tab-separated records begin with `ALGORITHM`, `RUN`, `IDLE`, `JOB`, `AVERAGES`
and `CPU`. Intervals use half-open boundaries `[start, end)`. Job metrics retain
manifest order, regardless of completion order:

- Completion: end of the final execution interval.
- Turnaround: completion minus arrival.
- Waiting: turnaround minus burst.
- Response: first execution start minus arrival.
- CPU utilization: busy time divided by elapsed time from zero, expressed as a
  percentage; initial and intermediate idle time both count in the denominator.

Integer metrics retain exact values. Averages and utilization use `long double`
and are displayed to two decimal places. Invalid input exits 2. Event-budget,
time-overflow, allocation or I/O failures exit 1. Diagnostics go to stderr;
failed simulations do not publish partial schedules.

## Evidence and learning

- [Architecture and invariants](docs/architecture.md)
- [Actual measured verification](docs/verification.md)
- [Actual demonstration transcript](docs/demo.txt)
- [Learning guide](docs/learning-guide.md)
- [Structured project report](docs/project-report.md)

Personal documentation review, walkthrough and independent change remain pending.
The reserved preemptive Shortest Remaining Time First (SRTF) challenge is
intentionally unimplemented.

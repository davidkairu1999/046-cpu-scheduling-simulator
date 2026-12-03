# Project 046 — CPU Scheduling Simulator

## Implemented functionality

A C17 event-driven simulator for FCFS, nonpreemptive SJF and configurable-quantum
RR. It validates bounded synthetic manifests, emits chronological RUN/IDLE Gantt
intervals from time zero, and reports completion, turnaround, waiting, response,
averages and CPU utilization. No real workload process or operating-system
scheduling policy is changed.

## Architecture and engineering decisions

Fixed-size input/scratch arrays bound workloads; one bounded owned allocation
holds output intervals. Stable arrival/input ties and arrivals-before-requeue
ordering make results reproducible. Time advances directly to execution or idle
endpoints, with checked arithmetic and event limits. Results publish only after
the whole simulation succeeds; failures free temporary output and preserve the
caller's result.

Per-job metrics retain input order and derive from exact integer boundaries.
Idle time is explicit and included in utilization. Rounded floating output is
kept separate from exact event and metric values. Zero context-switch overhead,
one burst per job and no I/O keep the educational model focused.

## Verification and publication

[Measured verification](verification.md), [machine-readable results](verification.json)
and [actual demo output](demo.txt) record executed checks. Local macOS evidence is
distinct from the matching published Linux CI run. The release checkpoint records
the final SHA and successful workflow after GitHub verification.

Completed local verification passed strict normal/debug builds, 10 C cases
(364,234 assertions, including 600 seeded comparisons with a unit-tick reference),
17 executable integration cases, separate ASan/UBSan suites and the actual demo.
LLVM measured 358/364 source lines (98.35%) and 300/342 branch outcomes (87.72%).
These are Apple Clang 21 arm64 macOS measurements. TSan and a third-party C
dependency audit are not applicable.

## Limitations and learning

No priorities, I/O, multiple CPUs, real process execution, operating-system
changes or context-switch overhead are implemented. Preemptive SRTF remains the
reserved independent challenge. Documentation review, personal walkthrough and
independent change remain pending; see the [learning guide](learning-guide.md).

## Draft résumé evidence

Built a deterministic C17 CPU scheduling simulator with event-driven FCFS, SJF
and Round Robin, stable boundary ordering, checked time/event limits and exact
per-job metrics; verified hand-calculated schedules and independent randomized
reference/conservation cases through executable tests, sanitizers and measured
source coverage.

This describes implementation evidence and does not claim personal mastery or
production operating-system scheduler experience.

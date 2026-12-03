# Scheduling simulation architecture

## Model and ownership

`include/scheduler.h` defines workload, interval, metric, status and result types.
`src/scheduler.c` validates records and implements event-driven algorithms.
`src/main.c` reads a bounded explicit manifest and prints a validated result.
Only synthetic data is scheduled; the program does not fork jobs, sleep for burst
durations or change operating-system priorities.

Each job has an immutable ID, arrival and positive CPU burst. The model is one CPU,
one burst per job, no I/O and zero dispatch/context-switch cost. A result owns one
bounded interval allocation; per-job metrics are fixed-size storage inside the
result. Initialize results to zero, do not copy live results by value, and call
`sched_result_destroy` to release them. Job inputs remain unchanged. Interval job
indices refer back to the original manifest order; IDLE uses a separate sentinel.

Simulation constructs a local result and assigns it to the caller only after
complete success. Allocation failure, time overflow or event exhaustion frees
temporary output and leaves the caller's result unchanged. Destroying an empty
result is valid and repeatable.

## Event-driven execution

```text
ready job exists -> choose job -> jump to burst/slice end -> update ready state
        |
        no
        v
emit idle interval -> jump to next arrival -> choose again
```

Time never advances one unit at a time in the implementation. Huge arrival gaps
therefore produce one interval rather than a loop over every idle unit.

Named manifests open read-only with nonblocking and no-follow flags, then must
pass a regular-file check before reading. This prevents a named FIFO from making
file opening wait. Explicit `FILE -` supports standard input; it can wait for
valid unfinished input. A forbidden byte or the 129th line byte rejects the
manifest immediately, even if its input writer has not sent a newline.

FCFS and SJF scan the bounded job array for an available unfinished job. FCFS
selects by `(arrival, input index)`. Nonpreemptive SJF selects by
`(burst, arrival, input index)` among jobs with `arrival <= now`, then executes
the entire burst. A later shorter job cannot interrupt it.

RR first builds a stable arrival/index order and maintains a fixed-size ring of
ready indices. A dispatch executes `min(remaining, quantum)`. At its endpoint,
all arrivals through that time enter in arrival/input order, then the unfinished
current job joins the tail. This includes arrivals exactly at the endpoint.
Completed jobs are never requeued. Each dispatch remains its own Gantt interval,
including consecutive slices of a lone job.

## Interval and queue invariants

- The timeline begins at zero and has no gaps or overlaps: idle is explicit.
- Every interval has positive duration; a job cannot start before its arrival.
- Each job executes for exactly its requested burst across all RUN intervals.
- RR dispatch duration never exceeds quantum, and each ready job occurs once
  in the queue. The running job is outside the queue until requeue.
- Completion is the end of the last RUN interval; first start is recorded once.
- Metric rows remain in original input order, not hash, identifier or finish order.

## Bounds and arithmetic

Workloads contain at most 64 jobs and manifests at most 256 lines of 128 bytes.
Unsigned decimal parsing checks before multiplication/addition, and IDs have
bounded validation. Duplicate IDs, zero bursts, missing/extra fields, invalid
algorithms and inappropriate quanta are rejected.

The sum of bursts and every time advance use checked `uint64_t` addition.
Subtractions follow proven ordering: completion and first start are at/after
arrival, and turnaround contains the complete burst. Averages accumulate in
`long double` to avoid integer-sum overflow; only display rounds them.

For RR, dispatch count is computed as
`burst / quantum + (burst % quantum != 0)`, avoiding the overflowing
`(burst + quantum - 1) / quantum` form. A workload exceeding 100,000 dispatches
is rejected before allocation. Capacity includes room for possible idle
intervals but never exceeds 100,000 total intervals. Actual interval insertion
checks that bound too: 100,000 dispatches plus an initial idle interval is refused.
Allocation-size multiplication is checked.

The interval allocation is at most `100000 * sizeof(SchedInterval)` bytes;
scratch arrays and the ready ring are bounded by 64 jobs. FCFS/SJF are O(n²),
and RR uses O(n²) initial stable sorting plus O(dispatches + arrivals) queue
processing. These are analytical bounds, not measured performance claims.

## Metrics and a hand-calculated example

For A(0,5), B(1,3), C(2,1):

| Algorithm | Chronological execution |
| --- | --- |
| FCFS | A 0–5, B 5–8, C 8–9 |
| SJF | A 0–5, C 5–6, B 6–9 |
| RR, quantum 2 | A 0–2, B 2–4, C 4–5, A 5–7, B 7–8, A 8–9 |

RR completion times in input order are 9, 8, 5; turnaround is 9, 7, 3;
waiting is 4, 4, 2; response is 0, 1, 2. Total busy time is 9, elapsed time is
9 and utilization is 100%. An initial idle interval would increase elapsed time
without increasing busy time.

## Limitations

No actual processes, scheduling policy changes, I/O bursts, priorities,
context-switch overhead, multiple CPUs, preemptive SJF or SRTF are modeled.
Floating output is rounded and subject to platform floating-point precision;
integer event/metric values remain the primary exact evidence. Sanitizer-clean
tests do not prove every input or implementation defect absent.

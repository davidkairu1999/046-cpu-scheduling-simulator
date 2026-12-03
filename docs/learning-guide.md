# Learning guide

Personal documentation review, source walkthrough and independent change remain
pending. A published implementation does not establish personal mastery.

## Reading order

1. `include/scheduler.h`: distinguish input jobs, Gantt intervals and output metrics.
2. `sched_parse_job` and validation: identify rejected strings and workload bounds.
3. `nonpreemptive`: compare FCFS and SJF selection and idle jumps.
4. `round_robin`, `arrivals`, `enqueue`: draw the ready ring at a quantum boundary.
5. `sched_simulate`: find preflight limits, allocation ownership and commit point.
6. Metrics, tests and CLI output: reconcile calculations with the actual demo.

## Concepts explained

**Simulation models decisions, not real execution.** Arrival and burst are numbers.
The program jumps a simulated clock; it does not make the computer run a job for
that many seconds or change its scheduler.

**Preemption is a scheduling choice.** Nonpreemptive SJF lets the chosen job finish
even if a shorter job arrives. RR interrupts the simulated job at a quantum
boundary and lets it rejoin the ready queue if work remains.

**Tie rules are part of the algorithm.** Equal arrival/burst values need an explicit
last tie-breaker. Input order makes repeated simulations reproducible without
silently sorting by job name.

**Arrival ordering matters at boundaries.** A job arriving exactly when a slice
ends joins before the running job is requeued. Reversing these two operations
changes response times even when total busy time stays the same.

**Metrics answer different questions.** Response measures time until first
service; waiting measures all time ready but not running; turnaround measures
the whole arrival-to-completion duration. RR can improve response while producing
different waiting or turnaround outcomes.

**Idle time is still elapsed time.** Starting the chart at the first arrival would
hide initial idle time and change utilization. This model starts at zero.

## Prediction exercises

- Hand-draw all three schedules for A(0,5), B(1,3), C(2,1), with quantum 2 for RR.
  Calculate completion, turnaround, waiting and response before running the demo.
- Predict RR for A(0,4), B(2,1), quantum 2. Explain why B runs before A's second
  slice under the documented rule.
- Give three equal-arrival, equal-burst jobs IDs that are deliberately out of
  alphabetical order. Predict which tie order the simulator uses.
- Use A(3,2), B(8,1). Predict both idle intervals and utilization of 3/9.
- Predict the intervals for one job with burst 5 and quantum 2. Explain why the
  simulator keeps three consecutive RUN intervals instead of merging them.
- Predict how a huge quantum changes RR relative to FCFS for a small workload.

## Debugging exercises

- Break immediately before RR requeue. Write the current queue and newly arrived
  jobs on paper, then compare after stepping over the arrival loop.
- Temporarily reverse arrival/requeue ordering in a learner branch. Identify the
  focused test that fails, explain the changed response time, then restore it.
- Trace a manifest parse failure and verify no partial schedule is emitted.
- Trigger the test-only allocation failure. Verify the caller's result is still
  empty and a later valid simulation succeeds.
- Compare event-driven output with the independent unit-tick reference for one
  seeded test workload. Explain why different implementation approaches can
  still produce the same CPU timeline and metrics.
- Inspect line/branch coverage and identify a defensive failure path that ordinary
  hand schedules cannot reach.

## Interview questions

1. How do nonpreemptive SJF and SRTF differ?
2. Why is arrival/input ordering necessary for deterministic FCFS and RR?
3. Why can average response and average waiting tell different stories?
4. What does a smaller quantum change when context-switch cost is modeled as zero?
5. Why is a ready queue bounded by the number of jobs?
6. How can event-driven simulation handle a very large idle gap efficiently?
7. Which metric identities can detect an incorrect simulation?
8. Why is `(burst + quantum - 1) / quantum` unsafe without overflow checks?
9. Why should initial idle time appear in this utilization denominator?
10. What additional state would I/O bursts or multiple CPUs require?

## Reserved independent challenge — unimplemented

Implement preemptive Shortest Remaining Time First with deterministic ties.
Define how an arrival at a completion boundary is ordered, when an equal remaining
time causes or avoids preemption, and whether adjacent intervals merge. Keep
arithmetic and interval limits, then add hand-calculated schedules, boundary
tests and independent conservation/reference checks. SRTF is deliberately absent
from this implementation.

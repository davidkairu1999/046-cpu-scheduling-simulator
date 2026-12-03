#include "scheduler.h"
#include "faults.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static size_t cases, checks;
#define CHECK(expr) do { ++checks; if (!(expr)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); exit(1); \
} } while (0)

static void zero_result(const SchedResult *result)
{
    CHECK(result->intervals == NULL && result->interval_count == 0 && result->job_count == 0);
    CHECK(result->busy_time == 0 && result->elapsed_time == 0);
    CHECK(result->average_turnaround == 0 && result->average_waiting == 0);
    CHECK(result->average_response == 0 && result->cpu_utilization == 0);
}

static void conservation(const SchedJob *jobs, size_t count, const SchedResult *result)
{
    uint64_t executed[SCHED_MAX_JOBS] = {0}, first[SCHED_MAX_JOBS], finish[SCHED_MAX_JOBS] = {0};
    for (size_t i = 0; i < count; ++i) first[i] = UINT64_MAX;
    uint64_t cursor = 0, busy = 0;
    CHECK(result->job_count == count && result->interval_count > 0);
    for (size_t i = 0; i < result->interval_count; ++i) {
        SchedInterval interval = result->intervals[i];
        CHECK(interval.start == cursor && interval.end > interval.start);
        if (interval.job != SCHED_IDLE) {
            CHECK(interval.job < count);
            CHECK(interval.start >= jobs[interval.job].arrival);
            uint64_t duration = interval.end - interval.start;
            executed[interval.job] += duration; busy += duration;
            if (first[interval.job] == UINT64_MAX) first[interval.job] = interval.start;
            finish[interval.job] = interval.end;
        }
        cursor = interval.end;
    }
    long double turnaround = 0, waiting = 0, response = 0;
    for (size_t i = 0; i < count; ++i) {
        const SchedMetrics *metric = &result->metrics[i];
        CHECK(executed[i] == jobs[i].burst);
        CHECK(metric->first_start == first[i] && metric->completion == finish[i]);
        CHECK(metric->turnaround == finish[i] - jobs[i].arrival);
        CHECK(metric->waiting == metric->turnaround - jobs[i].burst);
        CHECK(metric->response == first[i] - jobs[i].arrival);
        turnaround += metric->turnaround; waiting += metric->waiting; response += metric->response;
    }
    CHECK(result->busy_time == busy && result->elapsed_time == cursor);
    CHECK(fabsl(result->average_turnaround - turnaround / count) < 1e-9L);
    CHECK(fabsl(result->average_waiting - waiting / count) < 1e-9L);
    CHECK(fabsl(result->average_response - response / count) < 1e-9L);
    CHECK(fabsl(result->cpu_utilization - (long double)busy / cursor * 100) < 1e-9L);
}

static void interval_is(const SchedResult *result, size_t index, size_t job, uint64_t start, uint64_t end)
{
    CHECK(index < result->interval_count);
    CHECK(result->intervals[index].job == job);
    CHECK(result->intervals[index].start == start && result->intervals[index].end == end);
}

static void hand_fcfs_sjf_rr(void)
{
    const SchedJob jobs[] = {{"A", 0, 5}, {"B", 1, 3}, {"C", 2, 1}};
    SchedResult result = {0};
    CHECK(sched_simulate(jobs, 3, SCHED_FCFS, 0, &result) == SCHED_OK);
    CHECK(result.interval_count == 3);
    interval_is(&result, 0, 0, 0, 5); interval_is(&result, 1, 1, 5, 8); interval_is(&result, 2, 2, 8, 9);
    CHECK(result.metrics[1].waiting == 4 && result.metrics[2].response == 6);
    conservation(jobs, 3, &result); sched_result_destroy(&result);
    CHECK(sched_simulate(jobs, 3, SCHED_SJF, 0, &result) == SCHED_OK);
    CHECK(result.interval_count == 3);
    interval_is(&result, 0, 0, 0, 5); interval_is(&result, 1, 2, 5, 6); interval_is(&result, 2, 1, 6, 9);
    CHECK(result.metrics[1].waiting == 5 && result.metrics[2].response == 3);
    conservation(jobs, 3, &result); sched_result_destroy(&result);
    CHECK(sched_simulate(jobs, 3, SCHED_RR, 2, &result) == SCHED_OK);
    CHECK(result.interval_count == 6);
    const size_t order[] = {0, 1, 2, 0, 1, 0};
    const uint64_t starts[] = {0, 2, 4, 5, 7, 8}, ends[] = {2, 4, 5, 7, 8, 9};
    for (size_t i = 0; i < 6; ++i) interval_is(&result, i, order[i], starts[i], ends[i]);
    CHECK(result.metrics[0].waiting == 4 && result.metrics[1].response == 1 && result.metrics[2].completion == 5);
    conservation(jobs, 3, &result); sched_result_destroy(&result);
    zero_result(&result); sched_result_destroy(&result); sched_result_destroy(NULL);
}

static void idle_intervals_and_unsorted_input(void)
{
    const SchedJob jobs[] = {{"late", 8, 1}, {"early", 2, 2}};
    const SchedAlgorithm algorithms[] = {SCHED_FCFS, SCHED_SJF, SCHED_RR};
    for (size_t algorithm = 0; algorithm < 3; ++algorithm) {
        SchedResult result = {0};
        CHECK(sched_simulate(jobs, 2, algorithms[algorithm], algorithm == 2 ? 3 : 0, &result) == SCHED_OK);
        CHECK(result.interval_count == 4);
        interval_is(&result, 0, SCHED_IDLE, 0, 2); interval_is(&result, 1, 1, 2, 4);
        interval_is(&result, 2, SCHED_IDLE, 4, 8); interval_is(&result, 3, 0, 8, 9);
        CHECK(fabsl(result.cpu_utilization - 100.0L / 3) < 1e-9L);
        conservation(jobs, 2, &result); sched_result_destroy(&result);
    }
}

static void ties_and_nonpreemption(void)
{
    const SchedJob ties[] = {{"z", 0, 2}, {"a", 0, 2}, {"short", 0, 1}};
    SchedResult result = {0};
    CHECK(sched_simulate(ties, 3, SCHED_FCFS, 0, &result) == SCHED_OK);
    interval_is(&result, 0, 0, 0, 2); interval_is(&result, 1, 1, 2, 4); interval_is(&result, 2, 2, 4, 5);
    conservation(ties, 3, &result); sched_result_destroy(&result);
    CHECK(sched_simulate(ties, 3, SCHED_SJF, 0, &result) == SCHED_OK);
    interval_is(&result, 0, 2, 0, 1); interval_is(&result, 1, 0, 1, 3); interval_is(&result, 2, 1, 3, 5);
    conservation(ties, 3, &result); sched_result_destroy(&result);
    const SchedJob later[] = {{"running", 0, 7}, {"new-short", 1, 1}};
    CHECK(sched_simulate(later, 2, SCHED_SJF, 0, &result) == SCHED_OK);
    interval_is(&result, 0, 0, 0, 7); interval_is(&result, 1, 1, 7, 8);
    conservation(later, 2, &result); sched_result_destroy(&result);
}

static void round_robin_boundary_order(void)
{
    const SchedJob jobs[] = {{"A", 0, 4}, {"B", 2, 1}};
    SchedResult result = {0};
    CHECK(sched_simulate(jobs, 2, SCHED_RR, 2, &result) == SCHED_OK);
    CHECK(result.interval_count == 3);
    interval_is(&result, 0, 0, 0, 2); interval_is(&result, 1, 1, 2, 3); interval_is(&result, 2, 0, 3, 5);
    conservation(jobs, 2, &result); sched_result_destroy(&result);
    CHECK(sched_simulate(jobs, 2, SCHED_RR, UINT64_MAX, &result) == SCHED_OK);
    interval_is(&result, 0, 0, 0, 4); interval_is(&result, 1, 1, 4, 5);
    conservation(jobs, 2, &result); sched_result_destroy(&result);
    const SchedJob single[] = {{"single", 0, 3}};
    CHECK(sched_simulate(single, 1, SCHED_RR, 1, &result) == SCHED_OK);
    CHECK(result.interval_count == 3);
    for (size_t i = 0; i < 3; ++i) interval_is(&result, i, 0, i, i + 1);
    sched_result_destroy(&result);
}

static void invalid_workloads(void)
{
    SchedJob jobs[] = {{"valid", 0, 1}, {"valid", 1, 1}};
    SchedResult result = {0};
    CHECK(sched_simulate(NULL, 1, SCHED_FCFS, 0, &result) == SCHED_INVALID);
    CHECK(sched_simulate(jobs, 0, SCHED_FCFS, 0, &result) == SCHED_INVALID);
    CHECK(sched_simulate(jobs, SCHED_MAX_JOBS + 1, SCHED_FCFS, 0, &result) == SCHED_INVALID);
    CHECK(sched_simulate(jobs, 1, SCHED_FCFS, 0, NULL) == SCHED_INVALID);
    CHECK(sched_simulate(jobs, 1, (SchedAlgorithm)99, 0, &result) == SCHED_INVALID);
    CHECK(sched_simulate(jobs, 1, SCHED_FCFS, 1, &result) == SCHED_INVALID);
    CHECK(sched_simulate(jobs, 1, SCHED_RR, 0, &result) == SCHED_INVALID);
    CHECK(sched_simulate(jobs, 2, SCHED_FCFS, 0, &result) == SCHED_INVALID);
    jobs[0].burst = 0;
    CHECK(sched_simulate(jobs, 1, SCHED_FCFS, 0, &result) == SCHED_INVALID);
    jobs[0].burst = 1; jobs[0].id[0] = '\0';
    CHECK(sched_simulate(jobs, 1, SCHED_FCFS, 0, &result) == SCHED_INVALID);
    strcpy(jobs[0].id, "bad.id");
    CHECK(sched_simulate(jobs, 1, SCHED_FCFS, 0, &result) == SCHED_INVALID);
    memset(jobs[0].id, 'a', sizeof(jobs[0].id));
    CHECK(sched_simulate(jobs, 1, SCHED_FCFS, 0, &result) == SCHED_INVALID);
    zero_result(&result);
}

static void overflow_and_event_limits(void)
{
    SchedResult result = {0};
    const SchedJob time_overflow[] = {{"A", UINT64_MAX, 1}};
    CHECK(sched_simulate(time_overflow, 1, SCHED_FCFS, 0, &result) == SCHED_OVERFLOW); zero_result(&result);
    const SchedJob sum_overflow[] = {{"A", 0, UINT64_MAX}, {"B", 0, 1}};
    CHECK(sched_simulate(sum_overflow, 2, SCHED_FCFS, 0, &result) == SCHED_OVERFLOW); zero_result(&result);
    const SchedJob too_many[] = {{"A", 0, SCHED_MAX_EVENTS + 1}};
    CHECK(sched_simulate(too_many, 1, SCHED_RR, 1, &result) == SCHED_LIMIT); zero_result(&result);
    const SchedJob exact[] = {{"A", 0, SCHED_MAX_EVENTS}};
    CHECK(sched_simulate(exact, 1, SCHED_RR, 1, &result) == SCHED_OK);
    CHECK(result.interval_count == SCHED_MAX_EVENTS); conservation(exact, 1, &result); sched_result_destroy(&result);
    const SchedJob idle_excess[] = {{"A", 1, SCHED_MAX_EVENTS}};
    CHECK(sched_simulate(idle_excess, 1, SCHED_RR, 1, &result) == SCHED_LIMIT); zero_result(&result);
}

static void allocation_failure_and_input_preservation(void)
{
    const SchedJob jobs[] = {{"A", 0, 3}, {"B", 1, 2}};
    unsigned char saved[sizeof(jobs)]; memcpy(saved, jobs, sizeof(jobs));
    SchedResult result = {0};
    sched_fault_reset(); sched_fault_fail_next();
    CHECK(sched_simulate(jobs, 2, SCHED_RR, 1, &result) == SCHED_NO_MEMORY);
    CHECK(sched_fault_calls() == 1); zero_result(&result);
    CHECK(memcmp(saved, jobs, sizeof(jobs)) == 0);
    sched_fault_reset();
    CHECK(sched_simulate(jobs, 2, SCHED_RR, 1, &result) == SCHED_OK);
    CHECK(sched_fault_calls() == 1);
    CHECK(memcmp(saved, jobs, sizeof(jobs)) == 0);
    conservation(jobs, 2, &result); sched_result_destroy(&result);
}

static void strict_line_parser(void)
{
    SchedJob job = {"sentinel", 11, 12};
    CHECK(sched_parse_job("  P_1-abc\t0 9\r", &job) == SCHED_OK);
    CHECK(strcmp(job.id, "P_1-abc") == 0 && job.arrival == 0 && job.burst == 9);
    CHECK(sched_parse_job("P 18446744073709551615 1", &job) == SCHED_OK);
    CHECK(job.arrival == UINT64_MAX);
    const char *bad[] = {"", "P", "P 1", "P 1 2 extra", "P -1 2", "P +1 2", "P 1 0",
        "P 1 -1", "bad.id 1 2", "abcdefghijklmnopq 1 2", "P 18446744073709551616 1"};
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i) {
        SchedJob before = job;
        CHECK(sched_parse_job(bad[i], &job) == SCHED_INVALID);
        CHECK(strcmp(job.id, before.id) == 0 && job.arrival == before.arrival && job.burst == before.burst);
    }
    CHECK(sched_parse_job("abcdefghijklmnop 0 1", &job) == SCHED_OK);
    char long_line[130]; memset(long_line, ' ', sizeof(long_line));
    memcpy(long_line, "P 0 1", 5); long_line[129] = '\0';
    CHECK(sched_parse_job(long_line, &job) == SCHED_INVALID);
}

static void maximum_ready_queue_wraparound(void)
{
    SchedJob jobs[SCHED_MAX_JOBS] = {0};
    for (size_t i = 0; i < SCHED_MAX_JOBS; ++i) {
        (void)snprintf(jobs[i].id, sizeof(jobs[i].id), "P%zu", i);
        jobs[i].burst = 2;
    }
    SchedResult result = {0};
    CHECK(sched_simulate(jobs, SCHED_MAX_JOBS, SCHED_RR, 1, &result) == SCHED_OK);
    CHECK(result.interval_count == 2 * SCHED_MAX_JOBS);
    for (size_t i = 0; i < 2 * SCHED_MAX_JOBS; ++i)
        interval_is(&result, i, i % SCHED_MAX_JOBS, i, i + 1);
    conservation(jobs, SCHED_MAX_JOBS, &result);
    sched_result_destroy(&result);
}

typedef struct { size_t trace[256]; uint64_t length; SchedMetrics metrics[SCHED_MAX_JOBS]; } Reference;

/* Independent integer-tick model, deliberately not event-driven like the application. */
static Reference tick_model(const SchedJob *jobs, size_t count, SchedAlgorithm algorithm, uint64_t quantum)
{
    Reference result = {0};
    uint64_t left[SCHED_MAX_JOBS]; int admitted[SCHED_MAX_JOBS] = {0};
    size_t queue[256], head = 0, tail = 0, running = SCHED_IDLE, complete = 0;
    uint64_t now = 0, slice = 0;
    for (size_t i = 0; i < count; ++i) { left[i] = jobs[i].burst; result.metrics[i].first_start = UINT64_MAX; }
    while (complete < count) {
        CHECK(now < sizeof(result.trace) / sizeof(result.trace[0]));
        if (algorithm == SCHED_RR) {
            /* On the first tick and after an idle tick, admit equal-time arrivals. */
            for (size_t i = 0; i < count; ++i) if (!admitted[i] && jobs[i].arrival <= now) {
                CHECK(tail < sizeof(queue) / sizeof(queue[0])); queue[tail++] = i; admitted[i] = 1;
            }
            if (running == SCHED_IDLE && head < tail) { running = queue[head++]; slice = 0; }
        } else if (running == SCHED_IDLE) {
            for (size_t i = 0; i < count; ++i) {
                if (left[i] == 0 || jobs[i].arrival > now) continue;
                if (running == SCHED_IDLE ||
                    (algorithm == SCHED_SJF && jobs[i].burst < jobs[running].burst) ||
                    ((algorithm == SCHED_FCFS || jobs[i].burst == jobs[running].burst) &&
                     (jobs[i].arrival < jobs[running].arrival ||
                      (jobs[i].arrival == jobs[running].arrival && i < running)))) running = i;
            }
        }
        result.trace[now] = running;
        if (running == SCHED_IDLE) { ++now; continue; }
        if (result.metrics[running].first_start == UINT64_MAX) result.metrics[running].first_start = now;
        --left[running]; ++slice; ++now;
        if (algorithm == SCHED_RR) {
            for (size_t i = 0; i < count; ++i) if (!admitted[i] && jobs[i].arrival <= now) {
                CHECK(tail < sizeof(queue) / sizeof(queue[0])); queue[tail++] = i; admitted[i] = 1;
            }
        }
        if (left[running] == 0) {
            result.metrics[running].completion = now; ++complete; running = SCHED_IDLE;
        } else if (algorithm == SCHED_RR && slice == quantum) {
            CHECK(tail < sizeof(queue) / sizeof(queue[0])); queue[tail++] = running; running = SCHED_IDLE;
        }
    }
    result.length = now;
    for (size_t i = 0; i < count; ++i) {
        result.metrics[i].turnaround = result.metrics[i].completion - jobs[i].arrival;
        result.metrics[i].waiting = result.metrics[i].turnaround - jobs[i].burst;
        result.metrics[i].response = result.metrics[i].first_start - jobs[i].arrival;
    }
    return result;
}

static uint32_t random_next(uint32_t *state)
{ *state = *state * UINT32_C(1664525) + UINT32_C(1013904223); return *state; }

static void randomized_tick_reference(void)
{
    uint32_t random = UINT32_C(0x460046);
    const SchedAlgorithm algorithms[] = {SCHED_FCFS, SCHED_SJF, SCHED_RR};
    for (size_t trial = 0; trial < 200; ++trial) {
        SchedJob jobs[6] = {0};
        size_t count = 1 + (random_next(&random) >> 16) % 6;
        for (size_t i = 0; i < count; ++i) {
            (void)snprintf(jobs[i].id, sizeof(jobs[i].id), "P%zu", i);
            jobs[i].arrival = (random_next(&random) >> 16) % 11;
            jobs[i].burst = 1 + (random_next(&random) >> 16) % 8;
        }
        for (size_t algorithm = 0; algorithm < 3; ++algorithm) {
            uint64_t quantum = algorithm == 2 ? 1 + (random_next(&random) >> 16) % 5 : 0;
            Reference expected = tick_model(jobs, count, algorithms[algorithm], quantum);
            SchedResult actual = {0};
            CHECK(sched_simulate(jobs, count, algorithms[algorithm], quantum, &actual) == SCHED_OK);
            CHECK(actual.elapsed_time == expected.length);
            for (size_t i = 0; i < actual.interval_count; ++i) {
                CHECK(actual.intervals[i].end <= expected.length);
                for (uint64_t tick = actual.intervals[i].start; tick < actual.intervals[i].end; ++tick)
                    CHECK(actual.intervals[i].job == expected.trace[tick]);
            }
            for (size_t i = 0; i < count; ++i) {
                CHECK(actual.metrics[i].first_start == expected.metrics[i].first_start);
                CHECK(actual.metrics[i].completion == expected.metrics[i].completion);
                CHECK(actual.metrics[i].turnaround == expected.metrics[i].turnaround);
                CHECK(actual.metrics[i].waiting == expected.metrics[i].waiting);
                CHECK(actual.metrics[i].response == expected.metrics[i].response);
            }
            conservation(jobs, count, &actual); sched_result_destroy(&actual);
        }
    }
}

static void run(const char *name, void (*test)(void))
{ test(); ++cases; printf("scheduler case %zu: %s passed\n", cases, name); }

int main(void)
{
    run("hand-calculated FCFS SJF RR", hand_fcfs_sjf_rr);
    run("idle intervals and unsorted input", idle_intervals_and_unsorted_input);
    run("stable ties and nonpreemption", ties_and_nonpreemption);
    run("RR arrival-before-requeue and quantum bounds", round_robin_boundary_order);
    run("invalid workloads", invalid_workloads);
    run("overflow and event limits", overflow_and_event_limits);
    run("allocation failure and input preservation", allocation_failure_and_input_preservation);
    run("strict workload line parser", strict_line_parser);
    run("64 simultaneous jobs and ready-queue wraparound", maximum_ready_queue_wraparound);
    run("600 seeded simulations versus tick reference", randomized_tick_reference);
    printf("scheduler cases: %zu; assertions: %zu passed\n", cases, checks);
    return 0;
}

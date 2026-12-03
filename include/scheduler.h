#ifndef PROJECT100_SCHEDULER_H
#define PROJECT100_SCHEDULER_H

#include <stddef.h>
#include <stdint.h>

#define SCHED_MAX_JOBS 64U
#define SCHED_ID_MAX 16U
#define SCHED_MAX_EVENTS 100000U
#define SCHED_MAX_LINE 128U
#define SCHED_IDLE SIZE_MAX

typedef enum { SCHED_FCFS, SCHED_SJF, SCHED_RR } SchedAlgorithm;
typedef enum {
    SCHED_OK = 0,
    SCHED_INVALID,
    SCHED_LIMIT,
    SCHED_OVERFLOW,
    SCHED_NO_MEMORY
} SchedStatus;

typedef struct {
    char id[SCHED_ID_MAX + 1];
    uint64_t arrival;
    uint64_t burst;
} SchedJob;

typedef struct { size_t job; uint64_t start, end; } SchedInterval;
typedef struct {
    uint64_t first_start, completion, turnaround, waiting, response;
} SchedMetrics;

/* Zero-initialize; owns intervals on success. Do not copy a live result by value. */
typedef struct {
    SchedInterval *intervals;
    size_t interval_count;
    size_t job_count;
    SchedMetrics metrics[SCHED_MAX_JOBS];
    uint64_t busy_time;
    uint64_t elapsed_time;
    long double average_turnaround;
    long double average_waiting;
    long double average_response;
    long double cpu_utilization;
} SchedResult;

SchedStatus sched_parse_job(const char *line, SchedJob *out);
SchedStatus sched_simulate(const SchedJob *jobs, size_t count, SchedAlgorithm algorithm,
                           uint64_t quantum, SchedResult *out);
void sched_result_destroy(SchedResult *result);

#endif

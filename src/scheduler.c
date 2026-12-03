#include "scheduler.h"

#include <stdlib.h>
#include <string.h>

static int id_valid(const char *id)
{
    size_t length = 0;
    while (length <= SCHED_ID_MAX && id[length] != '\0') {
        char c = id[length++];
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
              (c >= '0' && c <= '9') || c == '_' || c == '-')) return 0;
    }
    return length != 0 && length <= SCHED_ID_MAX;
}

static int space(char c)
{
    return c == ' ' || c == '\t' || c == '\r';
}

static int number(const char *text, size_t length, uint64_t *out)
{
    uint64_t value = 0;
    if (length == 0) return 0;
    for (size_t i = 0; i < length; ++i) {
        if (text[i] < '0' || text[i] > '9') return 0;
        unsigned digit = (unsigned)(text[i] - '0');
        if (value > (UINT64_MAX - digit) / 10) return 0;
        value = value * 10 + digit;
    }
    *out = value;
    return 1;
}

SchedStatus sched_parse_job(const char *line, SchedJob *out)
{
    if (line == NULL || out == NULL) return SCHED_INVALID;
    size_t length = 0;
    while (length <= SCHED_MAX_LINE && line[length] != '\0') ++length;
    if (length > SCHED_MAX_LINE) return SCHED_INVALID;
    const char *tokens[3];
    size_t lengths[3], position = 0;
    for (size_t i = 0; i < 3; ++i) {
        while (position < length && space(line[position])) ++position;
        size_t start = position;
        while (position < length && !space(line[position])) ++position;
        if (position == start) return SCHED_INVALID;
        tokens[i] = line + start;
        lengths[i] = position - start;
    }
    while (position < length && space(line[position])) ++position;
    if (position != length || lengths[0] > SCHED_ID_MAX) return SCHED_INVALID;
    SchedJob parsed = {0};
    memcpy(parsed.id, tokens[0], lengths[0]);
    if (!id_valid(parsed.id) || !number(tokens[1], lengths[1], &parsed.arrival) ||
        !number(tokens[2], lengths[2], &parsed.burst) || parsed.burst == 0) return SCHED_INVALID;
    *out = parsed;
    return SCHED_OK;
}

static int add(uint64_t left, uint64_t right, uint64_t *out)
{
    if (left > UINT64_MAX - right) return 0;
    *out = left + right;
    return 1;
}

static SchedStatus emit(SchedResult *result, size_t capacity, size_t job,
                        uint64_t start, uint64_t end)
{
    if (result->interval_count == capacity) return SCHED_LIMIT;
    result->intervals[result->interval_count++] = (SchedInterval){job, start, end};
    return SCHED_OK;
}

static int before(const SchedJob *jobs, size_t left, size_t right)
{
    return jobs[left].arrival < jobs[right].arrival ||
           (jobs[left].arrival == jobs[right].arrival && left < right);
}

static SchedStatus nonpreemptive(const SchedJob *jobs, size_t count, SchedAlgorithm algorithm,
                                 size_t capacity, SchedResult *result)
{
    unsigned char done[SCHED_MAX_JOBS] = {0};
    uint64_t now = 0;
    size_t completed = 0;
    while (completed < count) {
        size_t chosen = SCHED_IDLE;
        uint64_t next_arrival = UINT64_MAX;
        for (size_t i = 0; i < count; ++i) {
            if (done[i]) continue;
            if (jobs[i].arrival < next_arrival) next_arrival = jobs[i].arrival;
            if (jobs[i].arrival > now) continue;
            if (chosen == SCHED_IDLE ||
                (algorithm == SCHED_SJF && jobs[i].burst < jobs[chosen].burst) ||
                ((algorithm == SCHED_FCFS || jobs[i].burst == jobs[chosen].burst) &&
                 before(jobs, i, chosen))) chosen = i;
        }
        if (chosen == SCHED_IDLE) {
            SchedStatus status = emit(result, capacity, SCHED_IDLE, now, next_arrival);
            if (status != SCHED_OK) return status;
            now = next_arrival;
            continue;
        }
        uint64_t end;
        if (!add(now, jobs[chosen].burst, &end)) return SCHED_OVERFLOW;
        SchedStatus status = emit(result, capacity, chosen, now, end);
        if (status != SCHED_OK) return status;
        result->metrics[chosen].first_start = now;
        result->metrics[chosen].completion = end;
        done[chosen] = 1;
        ++completed;
        now = end;
    }
    result->elapsed_time = now;
    return SCHED_OK;
}

typedef struct { size_t items[SCHED_MAX_JOBS], head, length; } ReadyQueue;

static int enqueue(ReadyQueue *queue, size_t job)
{
    if (queue->length == SCHED_MAX_JOBS) return 0;
    queue->items[(queue->head + queue->length) % SCHED_MAX_JOBS] = job;
    ++queue->length;
    return 1;
}

static int arrivals(ReadyQueue *queue, const SchedJob *jobs, const size_t *order,
                     size_t count, size_t *cursor, uint64_t now)
{
    while (*cursor < count && jobs[order[*cursor]].arrival <= now) {
        if (!enqueue(queue, order[*cursor])) return 0;
        ++*cursor;
    }
    return 1;
}

static SchedStatus round_robin(const SchedJob *jobs, size_t count, uint64_t quantum,
                               size_t capacity, SchedResult *result)
{
    size_t order[SCHED_MAX_JOBS];
    uint64_t remaining[SCHED_MAX_JOBS];
    unsigned char started[SCHED_MAX_JOBS] = {0};
    for (size_t i = 0; i < count; ++i) {
        size_t position = i;
        while (position > 0 && before(jobs, i, order[position - 1])) {
            order[position] = order[position - 1];
            --position;
        }
        order[position] = i;
        remaining[i] = jobs[i].burst;
    }
    ReadyQueue queue = {0};
    uint64_t now = 0;
    size_t cursor = 0, completed = 0;
    while (completed < count) {
        if (!arrivals(&queue, jobs, order, count, &cursor, now)) return SCHED_LIMIT;
        if (queue.length == 0) {
            uint64_t next = jobs[order[cursor]].arrival;
            SchedStatus status = emit(result, capacity, SCHED_IDLE, now, next);
            if (status != SCHED_OK) return status;
            now = next;
            continue;
        }
        size_t job = queue.items[queue.head];
        queue.head = (queue.head + 1) % SCHED_MAX_JOBS;
        --queue.length;
        uint64_t duration = remaining[job] < quantum ? remaining[job] : quantum, end;
        if (!add(now, duration, &end)) return SCHED_OVERFLOW;
        SchedStatus status = emit(result, capacity, job, now, end);
        if (status != SCHED_OK) return status;
        if (!started[job]) {
            result->metrics[job].first_start = now;
            started[job] = 1;
        }
        remaining[job] -= duration;
        now = end;
        /* Arrivals at the exact slice endpoint precede the current job's requeue. */
        if (!arrivals(&queue, jobs, order, count, &cursor, now)) return SCHED_LIMIT;
        if (remaining[job] != 0) {
            if (!enqueue(&queue, job)) return SCHED_LIMIT;
        } else {
            result->metrics[job].completion = now;
            ++completed;
        }
    }
    result->elapsed_time = now;
    return SCHED_OK;
}

SchedStatus sched_simulate(const SchedJob *jobs, size_t count, SchedAlgorithm algorithm,
                           uint64_t quantum, SchedResult *out)
{
    if (jobs == NULL || out == NULL || count == 0 || count > SCHED_MAX_JOBS ||
        (algorithm != SCHED_FCFS && algorithm != SCHED_SJF && algorithm != SCHED_RR) ||
        (algorithm == SCHED_RR ? quantum == 0 : quantum != 0) || out->intervals != NULL ||
        out->interval_count != 0 || out->job_count != 0) return SCHED_INVALID;
    uint64_t busy = 0;
    size_t dispatches = 0;
    for (size_t i = 0; i < count; ++i) {
        if (!id_valid(jobs[i].id) || jobs[i].burst == 0) return SCHED_INVALID;
        for (size_t j = 0; j < i; ++j)
            if (strcmp(jobs[i].id, jobs[j].id) == 0) return SCHED_INVALID;
        if (!add(busy, jobs[i].burst, &busy)) return SCHED_OVERFLOW;
        uint64_t slices = algorithm == SCHED_RR ?
            jobs[i].burst / quantum + (jobs[i].burst % quantum != 0) : 1;
        if (slices > SCHED_MAX_EVENTS - dispatches) return SCHED_LIMIT;
        dispatches += (size_t)slices;
    }
    size_t capacity = dispatches + count;
    if (capacity > SCHED_MAX_EVENTS) capacity = SCHED_MAX_EVENTS;
    if (capacity > SIZE_MAX / sizeof(SchedInterval)) return SCHED_OVERFLOW;
    SchedResult result = {0};
    result.intervals = malloc(capacity * sizeof(*result.intervals));
    if (result.intervals == NULL) return SCHED_NO_MEMORY;
    result.job_count = count;
    result.busy_time = busy;
    SchedStatus status = algorithm == SCHED_RR ?
        round_robin(jobs, count, quantum, capacity, &result) :
        nonpreemptive(jobs, count, algorithm, capacity, &result);
    if (status != SCHED_OK) { free(result.intervals); return status; }
    long double turnaround = 0, waiting = 0, response = 0;
    for (size_t i = 0; i < count; ++i) {
        SchedMetrics *metrics = &result.metrics[i];
        metrics->turnaround = metrics->completion - jobs[i].arrival;
        metrics->waiting = metrics->turnaround - jobs[i].burst;
        metrics->response = metrics->first_start - jobs[i].arrival;
        turnaround += (long double)metrics->turnaround;
        waiting += (long double)metrics->waiting;
        response += (long double)metrics->response;
    }
    result.average_turnaround = turnaround / (long double)count;
    result.average_waiting = waiting / (long double)count;
    result.average_response = response / (long double)count;
    result.cpu_utilization = (long double)busy / (long double)result.elapsed_time * 100;
    *out = result;
    return SCHED_OK;
}

void sched_result_destroy(SchedResult *result)
{
    if (result == NULL) return;
    free(result->intervals);
    memset(result, 0, sizeof(*result));
}

#define _POSIX_C_SOURCE 200809L
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#include "scheduler.h"

#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define MAX_MANIFEST_LINES 256U

static const char *status_name(SchedStatus status)
{
    switch (status) {
    case SCHED_OK: return "OK";
    case SCHED_INVALID: return "INVALID";
    case SCHED_LIMIT: return "LIMIT";
    case SCHED_OVERFLOW: return "OVERFLOW";
    case SCHED_NO_MEMORY: return "NO_MEMORY";
    }
    return "INVALID";
}

static int report(SchedStatus status)
{
    fprintf(stderr, "ERROR\t%s\n", status_name(status));
    return status == SCHED_INVALID ? 2 : 1;
}

static void print_result(const SchedJob *jobs, SchedAlgorithm algorithm, uint64_t quantum,
                          const SchedResult *result)
{
    const char *name = algorithm == SCHED_FCFS ? "FCFS" : algorithm == SCHED_SJF ? "SJF" : "RR";
    printf("ALGORITHM\t%s", name);
    if (algorithm == SCHED_RR) printf("\tquantum=%" PRIu64, quantum);
    putchar('\n');
    for (size_t i = 0; i < result->interval_count; ++i) {
        const SchedInterval *interval = &result->intervals[i];
        if (interval->job == SCHED_IDLE)
            printf("IDLE\t%" PRIu64 "\t%" PRIu64 "\n", interval->start, interval->end);
        else printf("RUN\t%s\t%" PRIu64 "\t%" PRIu64 "\n",
                    jobs[interval->job].id, interval->start, interval->end);
    }
    for (size_t i = 0; i < result->job_count; ++i) {
        const SchedMetrics *metrics = &result->metrics[i];
        printf("JOB\t%s\tcompletion=%" PRIu64 "\tturnaround=%" PRIu64 "\twaiting=%" PRIu64
               "\tresponse=%" PRIu64 "\tfirst_start=%" PRIu64 "\n", jobs[i].id,
               metrics->completion, metrics->turnaround, metrics->waiting,
               metrics->response, metrics->first_start);
    }
    printf("AVERAGES\tturnaround=%.2Lf\twaiting=%.2Lf\tresponse=%.2Lf\n",
           result->average_turnaround, result->average_waiting, result->average_response);
    printf("CPU\tbusy=%" PRIu64 "\telapsed=%" PRIu64 "\tutilization=%.2Lf%%\n",
           result->busy_time, result->elapsed_time, result->cpu_utilization);
}

static int run(const SchedJob *jobs, size_t count, SchedAlgorithm algorithm, uint64_t quantum)
{
    SchedResult result = {0};
    SchedStatus status = sched_simulate(jobs, count, algorithm, quantum, &result);
    if (status != SCHED_OK) return report(status);
    print_result(jobs, algorithm, quantum, &result);
    sched_result_destroy(&result);
    if (fflush(stdout) != 0) { perror("output"); return 1; }
    return 0;
}

static int parse_quantum(const char *text, uint64_t *out)
{
    uint64_t value = 0;
    size_t length = 0;
    while (text[length] != '\0') {
        char c = text[length++];
        if (length > 20 || c < '0' || c > '9') return 0;
        unsigned digit = (unsigned)(c - '0');
        if (value > (UINT64_MAX - digit) / 10) return 0;
        value = value * 10 + digit;
    }
    if (length == 0 || value == 0) return 0;
    *out = value;
    return 1;
}

/* 0 EOF, 1 complete line, 2 invalid line, -1 read failure. */
static int read_line(FILE *input, char *line)
{
    size_t used = 0;
    int any = 0;
    for (;;) {
        int c = fgetc(input);
        if (c == EOF) {
            if (ferror(input)) return -1;
            if (!any) return 0;
            break;
        }
        any = 1;
        if (c == '\n') break;
        if ((c < 32 && c != '\t' && c != '\r') || c > 126 || used == SCHED_MAX_LINE) {
            line[used] = '\0';
            return 2;
        }
        line[used++] = (char)c;
    }
    line[used] = '\0';
    return 1;
}

static FILE *open_manifest(const char *path)
{
    if (strcmp(path, "-") == 0) return stdin;
    int descriptor = open(path, O_RDONLY | O_NONBLOCK | O_NOFOLLOW);
    if (descriptor < 0) return NULL;
    struct stat metadata;
    int checked = fstat(descriptor, &metadata);
    if (checked != 0 || !S_ISREG(metadata.st_mode)) {
        int saved = checked != 0 ? errno : EINVAL;
        (void)close(descriptor);
        errno = saved;
        return NULL;
    }
    FILE *input = fdopen(descriptor, "r");
    if (input == NULL) {
        int saved = errno;
        (void)close(descriptor);
        errno = saved;
    }
    return input;
}

static int blank(const char *line)
{
    for (; *line != '\0'; ++line)
        if (*line != ' ' && *line != '\t' && *line != '\r') return 0;
    return 1;
}

int main(int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "--help") == 0) {
        return puts("usage: sched-sim fcfs|sjf FILE\n"
                    "       sched-sim rr FILE QUANTUM\n"
                    "       sched-sim --demo | --help\n"
                    "Manifest: ID ARRIVAL BURST, one synthetic job per line. FILE - reads stdin.\n"
                    "Simulates only; does not alter operating-system scheduling.") == EOF ? 1 : 0;
    }
    if (argc == 2 && strcmp(argv[1], "--demo") == 0) {
        const SchedJob jobs[] = {{"A", 0, 5}, {"B", 1, 3}, {"C", 2, 1}};
        for (int algorithm = SCHED_FCFS; algorithm <= SCHED_RR; ++algorithm) {
            int status = run(jobs, 3, (SchedAlgorithm)algorithm, algorithm == SCHED_RR ? 2 : 0);
            if (status != 0) return status;
        }
        return 0;
    }
    SchedAlgorithm algorithm;
    uint64_t quantum = 0;
    if (argc == 3 && strcmp(argv[1], "fcfs") == 0) algorithm = SCHED_FCFS;
    else if (argc == 3 && strcmp(argv[1], "sjf") == 0) algorithm = SCHED_SJF;
    else if (argc == 4 && strcmp(argv[1], "rr") == 0 && parse_quantum(argv[3], &quantum))
        algorithm = SCHED_RR;
    else {
        fputs("usage: sched-sim fcfs|sjf FILE | rr FILE QUANTUM | --demo | --help\n", stderr);
        return 2;
    }
    FILE *input = open_manifest(argv[2]);
    if (input == NULL) { perror("manifest"); return 1; }
    SchedJob jobs[SCHED_MAX_JOBS];
    size_t count = 0;
    unsigned lines = 0;
    int status = 0;
    for (;;) {
        char line[SCHED_MAX_LINE + 1];
        int read_status = read_line(input, line);
        if (read_status == 0) break;
        if (read_status < 0) { perror("read manifest"); status = 1; break; }
        if (++lines > MAX_MANIFEST_LINES) { status = report(SCHED_LIMIT); break; }
        if (read_status == 2) { status = report(SCHED_INVALID); break; }
        if (blank(line)) continue;
        if (count == SCHED_MAX_JOBS) { status = report(SCHED_INVALID); break; }
        SchedStatus parsed = sched_parse_job(line, &jobs[count]);
        if (parsed != SCHED_OK) { status = report(parsed); break; }
        ++count;
    }
    if (input != stdin && fclose(input) != 0) { perror("close manifest"); status = 1; }
    if (status == 0) status = run(jobs, count, algorithm, quantum);
    return status;
}

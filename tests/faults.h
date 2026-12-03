#ifndef PROJECT100_SCHED_FAULTS_H
#define PROJECT100_SCHED_FAULTS_H
#include <stddef.h>
#include <stdlib.h>
void sched_fault_reset(void);
void sched_fault_fail_next(void);
size_t sched_fault_calls(void);
void *sched_test_malloc(size_t bytes);
#ifdef P100_FAULT_WRAP
#define malloc sched_test_malloc
#endif
#endif

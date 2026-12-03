#include "faults.h"
#include <errno.h>

static size_t calls;
static int fail_next;
void sched_fault_reset(void) { calls = 0; fail_next = 0; }
void sched_fault_fail_next(void) { fail_next = 1; }
size_t sched_fault_calls(void) { return calls; }
void *sched_test_malloc(size_t bytes)
{
    ++calls;
    if (fail_next) { fail_next = 0; errno = ENOMEM; return NULL; }
    return malloc(bytes);
}

#ifndef OOP_BENCH_HARNESS_H
#define OOP_BENCH_HARNESS_H

#include <stdint.h>

typedef enum {
    OOP_BENCH_GROUP_CORE = 0,
    OOP_BENCH_GROUP_RUNTIME,
    OOP_BENCH_GROUP_UTILITY,
    OOP_BENCH_GROUP_COMPOSITE,
    OOP_BENCH_GROUP_SUGAR
} OopBenchGroup;

/*
 * A benchmark callback performs `iterations` logical batches.  The harness
 * calibrates `iterations` so one timed sample takes roughly 100 ms, then runs
 * three samples and reports the median.  `ops_per_iteration` converts sample
 * time to ns/op; fold observable results into *sink so the work cannot be
 * optimized away.
 */
typedef void (*OopBenchFn)(uint64_t iterations, uint64_t *sink);

/* Return 1 on success, 0 on failure.  Called once before timing. */
typedef int (*OopBenchVerifyFn)(void);

void oop_bench_add(OopBenchGroup group, const char *name, uint64_t ops_per_iteration, OopBenchFn fn,
                   OopBenchVerifyFn verify);

void oop_bench_register_core(void);
void oop_bench_register_runtime(void);
void oop_bench_register_utility(void);
void oop_bench_register_composite(void);
void oop_bench_register_sugar(void);
void oop_bench_set_machine(int enabled);

int bench_run_all(void);

#endif

#include "bench_harness.h"

#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define OOP_BENCH_MAX_CASES      128
#define OOP_BENCH_SAMPLES        3
#define OOP_BENCH_TARGET_SECONDS 0.100
#define OOP_BENCH_MAX_ITERATIONS (1ULL << 40)

typedef struct {
    OopBenchGroup group;
    const char *name;
    uint64_t ops_per_iteration;
    OopBenchFn fn;
    OopBenchVerifyFn verify;
} OopBenchCase;

static OopBenchCase g_cases[OOP_BENCH_MAX_CASES];
static int g_case_count;
static int g_machine;

void oop_bench_set_machine(int enabled) {
    g_machine = enabled != 0;
}

static void write_field(FILE *out, const char *text) {
    if (text == NULL) return;
    for (const unsigned char *p = (const unsigned char *)text; *p != '\0'; p++) {
        switch (*p) {
        case '\\':
            fputs("\\\\", out);
            break;
        case '\t':
            fputs("\\t", out);
            break;
        case '\n':
            fputs("\\n", out);
            break;
        case '\r':
            fputs("\\r", out);
            break;
        default:
            fputc((int)*p, out);
            break;
        }
    }
}

static const char *group_title(OopBenchGroup group) {
    switch (group) {
    case OOP_BENCH_GROUP_CORE:
        return "Core API";
    case OOP_BENCH_GROUP_RUNTIME:
        return "Runtime";
    case OOP_BENCH_GROUP_UTILITY:
        return "Utility classes";
    case OOP_BENCH_GROUP_COMPOSITE:
        return "Composite scenarios";
    case OOP_BENCH_GROUP_SUGAR:
        return "Sugar comparison";
    default:
        return "Unknown";
    }
}

void oop_bench_add(OopBenchGroup group, const char *name, uint64_t ops_per_iteration, OopBenchFn fn,
                   OopBenchVerifyFn verify) {
    if (g_case_count >= OOP_BENCH_MAX_CASES) {
        fprintf(stderr, "bench: too many benchmark cases\n");
        abort();
    }
    if (ops_per_iteration == 0 || fn == NULL) {
        fprintf(stderr, "bench: invalid benchmark case \"%s\"\n", name);
        abort();
    }
    g_cases[g_case_count].group = group;
    g_cases[g_case_count].name = name;
    g_cases[g_case_count].ops_per_iteration = ops_per_iteration;
    g_cases[g_case_count].fn = fn;
    g_cases[g_case_count].verify = verify;
    g_case_count++;
}

static double now_seconds(void) {
#if defined(TIME_UTC)
    struct timespec ts;
    if (timespec_get(&ts, TIME_UTC) == TIME_UTC) {
        return (double)ts.tv_sec + (double)ts.tv_nsec / 1000000000.0;
    }
#endif
    return (double)clock() / (double)CLOCKS_PER_SEC;
}

static double measure(OopBenchFn fn, uint64_t iterations, uint64_t *sink) {
    double start = now_seconds();
    fn(iterations, sink);
    double elapsed = now_seconds() - start;
    return elapsed > 0.0 ? elapsed : 0.0;
}

static uint64_t seconds_to_ns(double seconds) {
    if (seconds <= 0.0) return 0;
    double ns = seconds * 1000000000.0;
    if (ns >= (double)UINT64_MAX) return UINT64_MAX;
    return (uint64_t)(ns + 0.5);
}

static double median3(double a, double b, double c) {
    double low_ab = a < b ? a : b;
    double high_ab = a < b ? b : a;
    double middle = c < high_ab ? c : high_ab;
    return low_ab > middle ? low_ab : middle;
}

int bench_run_all(void) {
    uint64_t sink = 0;
    int failed = 0;
    int passed = 0;
    int last_group = -1;
    double suite_start = now_seconds();

    if (g_machine) {
        printf("OOP_BENCH\t1\n");
        fflush(stdout);
    }

    for (int i = 0; i < g_case_count; i++) {
        const OopBenchCase *c = &g_cases[i];
        if ((int)c->group != last_group) {
            if (g_machine) {
                fputs("OOP_BENCH_GROUP\t", stdout);
                write_field(stdout, group_title(c->group));
                fputc('\n', stdout);
                fflush(stdout);
            } else {
                printf("\n== %s ==\n", group_title(c->group));
            }
            last_group = (int)c->group;
        }

        if (c->verify != NULL && !c->verify()) {
            if (g_machine) {
                fputs("OOP_BENCH_FAIL\t", stdout);
                write_field(stdout, c->name);
                fputs("\tcorrectness check failed\n", stdout);
                fflush(stdout);
            } else {
                fprintf(stderr, "FAIL %s: correctness check failed\n", c->name);
            }
            failed++;
            continue;
        }
        passed++;

        c->fn(1, &sink);

        uint64_t iterations = 1;
        double elapsed = measure(c->fn, iterations, &sink);
        while (elapsed < OOP_BENCH_TARGET_SECONDS && iterations <= OOP_BENCH_MAX_ITERATIONS / 2) {
            iterations *= 2;
            elapsed = measure(c->fn, iterations, &sink);
        }

        double samples[OOP_BENCH_SAMPLES];
        for (int s = 0; s < OOP_BENCH_SAMPLES; s++) {
            samples[s] = measure(c->fn, iterations, &sink);
        }
        double median = median3(samples[0], samples[1], samples[2]);

        double total_ops = (double)iterations * (double)c->ops_per_iteration;
        double ns_per_op = median > 0.0 ? median * 1000000000.0 / total_ops : 0.0;
        double mops = median > 0.0 ? total_ops / median / 1000000.0 : 0.0;

        if (g_machine) {
            fputs("OOP_BENCH_CASE\t", stdout);
            write_field(stdout, c->name);
            printf("\t%.3f\t%.3f\n", ns_per_op, mops);
        } else {
            printf("  %-52s %10.2f ns/op %10.3f Mops/s\n", c->name, ns_per_op, mops);
        }
        fflush(stdout);
    }

    double suite_seconds = now_seconds() - suite_start;
    if (g_machine) {
        printf("OOP_BENCH_SUMMARY\t%d\t%d\t%d\t%llu\n", g_case_count, passed, failed,
               (unsigned long long)seconds_to_ns(suite_seconds));
    } else {
        printf("\nSummary: %d benchmarks, %d passed, %d failed in %.3fs\n", g_case_count, passed,
               failed, suite_seconds);
        printf("sink: %llu\n", (unsigned long long)sink);
    }
    fflush(stdout);
    return failed != 0 ? 1 : 0;
}

#include "test_harness.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

void oop_register_runtime_tests(void);
void oop_register_dispatch_tests(void);
void oop_register_object_mrc_tests(void);
void oop_register_number_tests(void);
void oop_register_object_ops_tests(void);
void oop_register_pointer_null_tests(void);
void oop_register_string_tests(void);
void oop_register_abstract_values_tests(void);
void oop_register_property_tests(void);
void oop_register_weak_tests(void);
void oop_register_array_tests(void);
void oop_register_dictionary_tests(void);
void oop_register_integration_tests(void);
void oop_register_qa_tests(void);
void oop_register_core_header_purity_tests(void);

/* Wall-clock seconds using C11 timespec_get when the C library provides it;
 * MinGW's MSVCRT target lacks it, so fall back to standard clock(). */
static double now_seconds(void) {
#if defined(TIME_UTC)
    struct timespec ts;
    if (timespec_get(&ts, TIME_UTC) == TIME_UTC) {
        return (double)ts.tv_sec + (double)ts.tv_nsec / 1000000000.0;
    }
#endif
    return (double)clock() / (double)CLOCKS_PER_SEC;
}

static uint64_t seconds_to_ns(double seconds) {
    if (seconds <= 0.0) return 0;
    double ns = seconds * 1000000000.0;
    if (ns >= (double)UINT64_MAX) return UINT64_MAX;
    return (uint64_t)(ns + 0.5);
}

static void emit_test_field(const char *text) {
    oop_test_write_field(stdout, text);
}

static void register_all_tests(void) {
    oop_register_runtime_tests();
    oop_register_dispatch_tests();
    oop_register_object_mrc_tests();
    oop_register_number_tests();
    oop_register_object_ops_tests();
    oop_register_pointer_null_tests();
    oop_register_string_tests();
    oop_register_abstract_values_tests();
    oop_register_property_tests();
    oop_register_weak_tests();
    oop_register_array_tests();
    oop_register_dictionary_tests();
    oop_register_integration_tests();
    oop_register_qa_tests();
    oop_register_core_header_purity_tests();
}

int main(int argc, char **argv) {
    int machine = 0;
    int first_arg = 1;
    while (first_arg < argc && strcmp(argv[first_arg], "--machine") == 0) {
        machine = 1;
        first_arg++;
    }

    oop_test_set_argv0(argv[0]);
    register_all_tests();

    int count = 0;
    const OopTestCase *tests = oop_test_all(&count);

    if (argc - first_arg == 1) {
        const char *child_name = argv[first_arg];
        oop_test_set_machine(machine);
        for (int i = 0; i < count; i++) {
            if (strcmp(tests[i].name, child_name) == 0) {
                tests[i].fn();
                return oop_test_failures != 0 ? 1 : 0;
            }
        }
        fprintf(stderr, "unknown test case: %s\n", child_name);
        return 2;
    }
    if (argc != first_arg) {
        fprintf(stderr, "usage: %s [--machine] [test_name]\n", argv[0]);
        return 2;
    }

    oop_test_set_machine(machine);
    if (machine) {
        printf("OOP_TEST\t1\n");
        fflush(stdout);
    }

    int passed = 0;
    int failed = 0;
    double total_seconds = 0.0;
    for (int i = 0; i < count; i++) {
        oop_test_failures = 0;
        if (machine) {
            fputs("OOP_TEST_RUN\t", stdout);
            emit_test_field(tests[i].name);
            fputc('\n', stdout);
            fflush(stdout);
        } else {
            printf("RUN  %s\n", tests[i].name);
            fflush(stdout);
        }

        double start = now_seconds();
        if (tests[i].expects_abort) {
            oop_test_expect_abort(tests[i].name);
        } else {
            tests[i].fn();
        }
        double elapsed = now_seconds() - start;
        if (elapsed < 0.0) {
            elapsed = 0.0;
        }
        total_seconds += elapsed;

        if (machine) {
            fputs(oop_test_failures == 0 ? "OOP_TEST_PASS\t" : "OOP_TEST_FAIL\t", stdout);
            emit_test_field(tests[i].name);
            printf("\t%llu\n", (unsigned long long)seconds_to_ns(elapsed));
            fflush(stdout);
        } else if (oop_test_failures == 0) {
            printf("PASS %s (%.3fs)\n", tests[i].name, elapsed);
            passed++;
        } else {
            printf("FAIL %s (%.3fs)\n", tests[i].name, elapsed);
            failed++;
        }
        if (machine) {
            if (oop_test_failures == 0) {
                passed++;
            } else {
                failed++;
            }
        }
    }
    if (machine) {
        printf("OOP_TEST_SUMMARY\t%d\t%d\t%d\t%llu\n", count, passed, failed,
               (unsigned long long)seconds_to_ns(total_seconds));
    } else {
        printf("\nSummary: %d passed, %d failed, %d total in %.3fs\n", passed, failed, count,
               total_seconds);
    }
    fflush(stdout);
    return failed != 0 ? 1 : 0;
}

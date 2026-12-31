#include "test_harness.h"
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
}

int main(int argc, char **argv) {
    oop_test_set_argv0(argv[0]);
    register_all_tests();

    int count = 0;
    const OopTestCase *tests = oop_test_all(&count);

    if (argc == 2) {
        for (int i = 0; i < count; i++) {
            if (strcmp(tests[i].name, argv[1]) == 0) {
                tests[i].fn();
                return oop_test_failures != 0 ? 1 : 0;
            }
        }
        fprintf(stderr, "unknown test case: %s\n", argv[1]);
        return 2;
    }
    if (argc != 1) {
        fprintf(stderr, "usage: %s [test_name]\n", argv[0]);
        return 2;
    }

    int passed = 0;
    int failed = 0;
    double total_seconds = 0.0;
    for (int i = 0; i < count; i++) {
        oop_test_failures = 0;
        printf("RUN  %s\n", tests[i].name);
        fflush(stdout);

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

        if (oop_test_failures == 0) {
            printf("PASS %s (%.3fs)\n", tests[i].name, elapsed);
            passed++;
        } else {
            printf("FAIL %s (%.3fs)\n", tests[i].name, elapsed);
            failed++;
        }
        fflush(stdout);
    }
    printf("\nSummary: %d passed, %d failed, %d total in %.3fs\n",
           passed, failed, count, total_seconds);
    fflush(stdout);
    return failed != 0 ? 1 : 0;
}

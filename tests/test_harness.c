#include "test_harness.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define OOP_MAX_TESTS 512
#define OOP_ABORT_LOG ".oop_abort_child.log"
#define OOP_ABORT_LOG_MAX 4096

static OopTestCase g_tests[OOP_MAX_TESTS];
static int g_test_count;
static const char *g_argv0 = "";

int oop_test_failures;

void oop_test_add(const char *name, OopTestFn fn, int expects_abort) {
    if (g_test_count >= OOP_MAX_TESTS) abort();
    g_tests[g_test_count].name = name;
    g_tests[g_test_count].fn = fn;
    g_tests[g_test_count].expects_abort = expects_abort;
    g_test_count++;
}

void oop_test_set_argv0(const char *argv0) {
    g_argv0 = argv0 ? argv0 : "";
}

void oop_test_expect_abort(const char *child_name) {
    char cmd[1024];
    (void)remove(OOP_ABORT_LOG);
    int written = snprintf(cmd, sizeof cmd, "\"%s\" %s 2> %s",
                           g_argv0, child_name, OOP_ABORT_LOG);
    if (written < 0 || (size_t)written >= sizeof cmd) {
        fprintf(stderr, "FAIL: abort-test command truncated for child test %s\n",
                child_name);
        oop_test_failures++;
        (void)remove(OOP_ABORT_LOG);
        return;
    }
    int rc = system(cmd);
    if (rc == 0 || rc == -1 || rc == 1 || rc == 2) {
        fprintf(stderr, "FAIL: expected abort in child test %s (status %d)\n",
                child_name, rc);
        oop_test_failures++;
        (void)remove(OOP_ABORT_LOG);
        return;
    }
    FILE *log = fopen(OOP_ABORT_LOG, "r");
    if (log == NULL) {
        fprintf(stderr, "FAIL: abort test %s produced no stderr log (status %d)\n",
                child_name, rc);
        oop_test_failures++;
        (void)remove(OOP_ABORT_LOG);
        return;
    }
    char text[OOP_ABORT_LOG_MAX];
    size_t nread = fread(text, 1, sizeof text - 1, log);
    text[nread] = '\0';
    fclose(log);
    if (nread == 0) {
        fprintf(stderr, "FAIL: abort test %s produced an empty stderr log (status %d)\n",
                child_name, rc);
        oop_test_failures++;
        (void)remove(OOP_ABORT_LOG);
        return;
    }
    if (strstr(text, "oop:") == NULL) {
        fprintf(stderr, "FAIL: abort test %s stderr lacks \"oop:\" diagnostic (status %d)\n",
                child_name, rc);
        oop_test_failures++;
        (void)remove(OOP_ABORT_LOG);
        return;
    }
    (void)remove(OOP_ABORT_LOG);
}

const OopTestCase *oop_test_all(int *count) {
    if (count) *count = g_test_count;
    return g_tests;
}

#include "test_harness.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define OOP_MAX_TESTS     512
#define OOP_ABORT_LOG     ".oop_abort_child.log"
#define OOP_ABORT_LOG_MAX 4096

static OopTestCase g_tests[OOP_MAX_TESTS];
static int g_test_count;
static const char *g_argv0 = "";
static int g_machine;

int oop_test_failures;

void oop_test_set_machine(int enabled) {
    g_machine = enabled != 0;
}

void oop_test_write_field(FILE *out, const char *text) {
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

void oop_test_record_failure(const char *file, int line, const char *message) {
    oop_test_failures++;
    if (g_machine) {
        fputs("OOP_TEST_DETAIL\t", stdout);
        oop_test_write_field(stdout, file);
        printf(":%d: ", line);
        oop_test_write_field(stdout, message);
        fputc('\n', stdout);
        fflush(stdout);
    } else {
        fprintf(stderr, "FAIL %s:%d: %s\n", file, line, message);
    }
}

static void abort_failf(const char *fmt, ...) {
    char text[OOP_ABORT_LOG_MAX + 256];
    va_list args;
    va_start(args, fmt);
    (void)vsnprintf(text, sizeof text, fmt, args);
    va_end(args);
    oop_test_failures++;
    if (g_machine) {
        fputs("OOP_TEST_DETAIL\t", stdout);
        oop_test_write_field(stdout, text);
        fputc('\n', stdout);
        fflush(stdout);
    } else {
        fprintf(stderr, "FAIL: %s\n", text);
    }
}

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
    int written = snprintf(cmd, sizeof cmd, "\"%s\" %s 2> %s", g_argv0, child_name, OOP_ABORT_LOG);
    if (written < 0 || (size_t)written >= sizeof cmd) {
        abort_failf("abort-test command truncated for child test %s", child_name);
        (void)remove(OOP_ABORT_LOG);
        return;
    }
    // NOLINTNEXTLINE(bugprone-command-processor,cert-env33-c): child process abort test
    int rc = system(cmd);
    if (rc == 0 || rc == -1 || rc == 1 || rc == 2) {
        abort_failf("expected abort in child test %s (status %d)", child_name, rc);
        (void)remove(OOP_ABORT_LOG);
        return;
    }
    FILE *log = fopen(OOP_ABORT_LOG, "r");
    if (log == NULL) {
        abort_failf("abort test %s produced no stderr log (status %d)", child_name, rc);
        (void)remove(OOP_ABORT_LOG);
        return;
    }
    char text[OOP_ABORT_LOG_MAX];
    size_t nread = fread(text, 1, sizeof text - 1, log);
    text[nread] = '\0';
    fclose(log);
    if (nread == 0) {
        abort_failf("abort test %s produced an empty stderr log (status %d)", child_name, rc);
        (void)remove(OOP_ABORT_LOG);
        return;
    }
    if (strstr(text, "oop:") == NULL) {
        abort_failf("abort test %s stderr lacks \"oop:\" diagnostic (status %d)", child_name, rc);
        (void)remove(OOP_ABORT_LOG);
        return;
    }
    (void)remove(OOP_ABORT_LOG);
}

const OopTestCase *oop_test_all(int *count) {
    if (count) *count = g_test_count;
    return g_tests;
}

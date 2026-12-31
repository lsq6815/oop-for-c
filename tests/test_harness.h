#ifndef OOP_TEST_HARNESS_H
#define OOP_TEST_HARNESS_H
#include <stdio.h>
typedef void (*OopTestFn)(void);
typedef struct { const char *name; OopTestFn fn; int expects_abort; } OopTestCase;
void oop_test_add(const char *name, OopTestFn fn, int expects_abort);
void oop_test_set_argv0(const char *argv0);
void oop_test_expect_abort(const char *child_name);
const OopTestCase *oop_test_all(int *count);
extern int oop_test_failures;
#define TEST_ASSERT(cond) do { if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); oop_test_failures++; } } while (0)
#define TEST_ASSERT_PTR_EQ(a, b) do { const void *oop_a_ = (const void *)(a); const void *oop_b_ = (const void *)(b); if (oop_a_ != oop_b_) { fprintf(stderr, "FAIL %s:%d: %s == %s\n", __FILE__, __LINE__, #a, #b); oop_test_failures++; } } while (0)
#define TEST_ASSERT_INT_EQ(a, b) do { long long oop_a_ = (long long)(a); long long oop_b_ = (long long)(b); if (oop_a_ != oop_b_) { fprintf(stderr, "FAIL %s:%d: %s == %s (%lld vs %lld)\n", __FILE__, __LINE__, #a, #b, oop_a_, oop_b_); oop_test_failures++; } } while (0)
#endif

#include "bench_harness.h"

#include <oop/oop.h>
#include <stdio.h>

int main(void) {
    oop_runtime_init();

    oop_bench_register_core();
    oop_bench_register_runtime();
    oop_bench_register_utility();
    oop_bench_register_composite();

    return bench_run_all();
}

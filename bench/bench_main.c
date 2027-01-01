#include "bench_harness.h"

#include <oop/oop.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
    int machine = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--machine") == 0) {
            machine = 1;
        } else {
            fprintf(stderr, "usage: %s [--machine]\n", argv[0]);
            return 2;
        }
    }

    oop_runtime_init();
    oop_bench_set_machine(machine);

    oop_bench_register_core();
    oop_bench_register_runtime();
    oop_bench_register_utility();
    oop_bench_register_composite();
    oop_bench_register_sugar();

    return bench_run_all();
}

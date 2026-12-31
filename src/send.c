#include "oop_internal.h"
#include <stdarg.h>
#include <stdlib.h>

id send(id receiver, SEL name, ...) {
    if (receiver == nil) return nil;
    if (name == nil) oop_fatal("send: nil selector");
    oop_ensure_init();
    size_t argc = sel_getArity(name);

    id stack_buf[16];
    id *argv = stack_buf;
    if (argc > 16) {
        argv = malloc(argc * sizeof(id));
        if (!argv) oop_fatal("out of memory");
    }
    va_list ap;
    va_start(ap, name);
    for (size_t i = 0; i < argc; i++) {
        argv[i] = va_arg(ap, id);
    }
    va_end(ap);

    Class cls = object_getClass(receiver);
    Method m = oop_lookup_method(cls, name);
    if (m == nil) {
        if (argv != stack_buf) free(argv);
        oop_fatal("unrecognized selector \"%s\" sent to instance of class \"%s\"",
                  sel_getName(name), class_getName(cls));
    }
    id result = ((struct oop_method *)m)->imp(receiver, m, argv, argc);
    if (argv != stack_buf) free(argv);
    return result;
}

id sendSuper(id receiver, Method _cmd, SEL name, ...) {
    if (receiver == nil) return nil;
    if (_cmd == nil || object_getClass(_cmd) != MethodClass) {
        oop_fatal("sendSuper: invalid Method");
    }
    if (name == nil) oop_fatal("sendSuper: nil selector");
    oop_ensure_init();

    Class start = class_getSuperclass(method_getOwner(_cmd));
    size_t argc = sel_getArity(name);

    id stack_buf[16];
    id *argv = stack_buf;
    if (argc > 16) {
        argv = malloc(argc * sizeof(id));
        if (!argv) oop_fatal("out of memory");
    }
    va_list ap;
    va_start(ap, name);
    for (size_t i = 0; i < argc; i++) {
        argv[i] = va_arg(ap, id);
    }
    va_end(ap);

    Method m = start != nil ? oop_lookup_method(start, name) : nil;
    if (m == nil) {
        if (argv != stack_buf) free(argv);
        oop_fatal("no super implementation of selector \"%s\" for class \"%s\"",
                  sel_getName(name), class_getName(object_getClass(receiver)));
    }
    id result = ((struct oop_method *)m)->imp(receiver, m, argv, argc);
    if (argv != stack_buf) free(argv);
    return result;
}

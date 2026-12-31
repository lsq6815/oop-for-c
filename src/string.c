#include "oop_internal.h"
#include <stdlib.h>
#include <string.h>

/* String internal data (private to this module). */
struct oop_string {
    struct oop_object base;
    char *bytes;
    size_t length;
    size_t capacity;
};

static struct oop_string *as_string(id s, const char *where) {
    if (!oop_is_kind_of(s, String)) {
        oop_fatal("%s: receiver is not a String", where);
    }
    return (struct oop_string *)s;
}

static void reserve(struct oop_string *s, size_t need) {
    if (need <= s->capacity) return;
    if (need < s->length) oop_fatal("string: length overflow");
    size_t cap = s->capacity == 0 ? 16 : s->capacity;
    while (cap < need) {
        if (cap > SIZE_MAX / 2) {
            cap = need;
            break;
        }
        cap *= 2;
    }
    char *grown = realloc(s->bytes, cap);
    if (!grown) oop_fatal("out of memory growing string buffer");
    s->bytes = grown;
    s->capacity = cap;
}

id string_from_cstr(const char *s) {
    oop_ensure_init();
    if (!s) oop_fatal("string_from_cstr: nil C string");
    return string_from_bytes(s, strlen(s));
}

id string_from_bytes(const char *bytes, size_t len) {
    oop_ensure_init();
    if (!bytes && len > 0) oop_fatal("string_from_bytes: nil buffer with nonzero length");
    if (len == SIZE_MAX) oop_fatal("string_from_bytes: length too large");
    struct oop_string *s = (struct oop_string *)oop_alloc_raw(String);
    s->bytes = malloc(len + 1);
    if (!s->bytes) oop_fatal("out of memory allocating string");
    if (len > 0) memcpy(s->bytes, bytes, len);
    s->bytes[len] = '\0';
    s->length = len;
    s->capacity = len + 1;
    return (id)s;
}

const char *string_cstr(id s) {
    oop_ensure_init();
    struct oop_string *str = as_string(s, "string_cstr");
    return str->bytes;
}

static id string_init(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    struct oop_string *s = (struct oop_string *)self;
    free(s->bytes);
    s->bytes = malloc(16);
    if (!s->bytes) oop_fatal("out of memory allocating string");
    s->bytes[0] = '\0';
    s->length = 0;
    s->capacity = 16;
    return self;
}

static id string_length(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    struct oop_string *s = as_string(self, "length");
    return oop_autorelease_return(box_ullong((unsigned long long)s->length));
}

static id string_byte_at(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)argc;
    struct oop_string *s = as_string(self, "byteAt:");
    size_t idx = oop_number_to_index(args[0]);
    if (idx >= s->length) oop_fatal("byteAt: index out of range");
    return oop_autorelease_return(box_int((int)(unsigned char)s->bytes[idx]));
}

static id string_append_string(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)argc;
    struct oop_string *s = as_string(self, "appendString:");
    id other = args[0];
    if (other == nil || !oop_is_kind_of(other, String)) {
        oop_fatal("appendString: argument is not a String");
    }
    struct oop_string *o = (struct oop_string *)other;
    size_t add = o->length;
    size_t old_len = s->length;
    if (add > SIZE_MAX - old_len - 1) oop_fatal("appendString: length overflow");
    reserve(s, old_len + add + 1);
    /* Re-read source after reserve: when other == self, realloc may have moved it. */
    memcpy(s->bytes + old_len, o->bytes, add);
    s->length = old_len + add;
    s->bytes[s->length] = '\0';
    return nil;
}

static id string_is_equal(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)argc;
    struct oop_string *s = as_string(self, "isEqual:");
    id other = args[0];
    if (other == nil || !oop_is_kind_of(other, String)) {
        return oop_autorelease_return(box_bool(false));
    }
    struct oop_string *o = (struct oop_string *)other;
    int equal =
        s->length == o->length && (s->length == 0 || memcmp(s->bytes, o->bytes, s->length) == 0);
    return oop_autorelease_return(box_bool(equal != 0));
}

static id string_hash(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    struct oop_string *s = as_string(self, "hash");
    uint64_t h = 1469598103934665603ULL;
    for (size_t i = 0; i < s->length; i++) {
        h ^= (uint64_t)(unsigned char)s->bytes[i];
        h *= 1099511628211ULL;
    }
    return oop_autorelease_return(box_ullong((unsigned long long)h));
}

static id string_description(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    return self;
}

static id string_copy(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    struct oop_string *s = as_string(self, "copy");
    return string_from_bytes(s->bytes, s->length);
}

static id string_dealloc(id self, Method cmd, const id *args, size_t argc) {
    (void)args;
    (void)argc;
    struct oop_string *s = (struct oop_string *)self;
    free(s->bytes);
    s->bytes = NULL;
    s->length = 0;
    s->capacity = 0;
    return sendSuper(self, cmd, sel("dealloc"));
}

void oop_string_install(void) {
    ((struct oop_class *)String)->instance_size = sizeof(struct oop_string);
    class_addMethod(String, sel("init"), string_init, OOP_OWNERSHIP_AUTO);
    class_addMethod(String, sel("length"), string_length, OOP_OWNERSHIP_AUTO);
    class_addMethod(String, sel("byteAt:"), string_byte_at, OOP_OWNERSHIP_AUTO);
    class_addMethod(String, sel("appendString:"), string_append_string, OOP_OWNERSHIP_AUTO);
    class_addMethod(String, sel("isEqual:"), string_is_equal, OOP_OWNERSHIP_AUTO);
    class_addMethod(String, sel("hash"), string_hash, OOP_OWNERSHIP_AUTO);
    class_addMethod(String, sel("description"), string_description, OOP_OWNERSHIP_AUTO);
    class_addMethod(String, sel("copy"), string_copy, OOP_OWNERSHIP_AUTO);
    class_addMethod(String, sel("dealloc"), string_dealloc, OOP_OWNERSHIP_AUTO);
    oop_finalize_builtin(String);
}

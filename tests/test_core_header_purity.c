#include "test_harness.h"
#include <oop/oop.h>

#ifdef retain
#error "sugar macro retain leaked into <oop/oop.h>"
#endif
#ifdef release
#error "sugar macro release leaked into <oop/oop.h>"
#endif
#ifdef autorelease
#error "sugar macro autorelease leaked into <oop/oop.h>"
#endif
#ifdef retain_count
#error "sugar macro retain_count leaked into <oop/oop.h>"
#endif
#ifdef copy
#error "sugar macro copy leaked into <oop/oop.h>"
#endif
#ifdef description
#error "sugar macro description leaked into <oop/oop.h>"
#endif
#ifdef hash
#error "sugar macro hash leaked into <oop/oop.h>"
#endif
#ifdef equal
#error "sugar macro equal leaked into <oop/oop.h>"
#endif
#ifdef is_kind_of
#error "sugar macro is_kind_of leaked into <oop/oop.h>"
#endif
#ifdef is_member_of
#error "sugar macro is_member_of leaked into <oop/oop.h>"
#endif
#ifdef responds_to
#error "sugar macro responds_to leaked into <oop/oop.h>"
#endif
#ifdef null
#error "sugar macro null leaked into <oop/oop.h>"
#endif
#ifdef OBJECT_ALLOC
#error "sugar macro OBJECT_ALLOC leaked into <oop/oop.h>"
#endif
#ifdef OBJECT_NEW
#error "sugar macro OBJECT_NEW leaked into <oop/oop.h>"
#endif
#ifdef OBJECT_INIT
#error "sugar macro OBJECT_INIT leaked into <oop/oop.h>"
#endif
#ifdef ARRAY_COUNT
#error "sugar macro ARRAY_COUNT leaked into <oop/oop.h>"
#endif
#ifdef ARRAY_OBJECT_AT_INDEX
#error "sugar macro ARRAY_OBJECT_AT_INDEX leaked into <oop/oop.h>"
#endif
#ifdef ARRAY_ADD_OBJECT
#error "sugar macro ARRAY_ADD_OBJECT leaked into <oop/oop.h>"
#endif
#ifdef ARRAY_REPLACE_OBJECT_AT_INDEX_WITH_OBJECT
#error "sugar macro ARRAY_REPLACE_OBJECT_AT_INDEX_WITH_OBJECT leaked into <oop/oop.h>"
#endif
#ifdef ARRAY_REMOVE_OBJECT_AT_INDEX
#error "sugar macro ARRAY_REMOVE_OBJECT_AT_INDEX leaked into <oop/oop.h>"
#endif
#ifdef ARRAY_REMOVE_ALL_OBJECTS
#error "sugar macro ARRAY_REMOVE_ALL_OBJECTS leaked into <oop/oop.h>"
#endif
#ifdef ARRAY_CONTAINS_OBJECT
#error "sugar macro ARRAY_CONTAINS_OBJECT leaked into <oop/oop.h>"
#endif
#ifdef DICT_COUNT
#error "sugar macro DICT_COUNT leaked into <oop/oop.h>"
#endif
#ifdef DICT_OBJECT_FOR_KEY
#error "sugar macro DICT_OBJECT_FOR_KEY leaked into <oop/oop.h>"
#endif
#ifdef DICT_SET_OBJECT_FOR_KEY
#error "sugar macro DICT_SET_OBJECT_FOR_KEY leaked into <oop/oop.h>"
#endif
#ifdef DICT_REMOVE_OBJECT_FOR_KEY
#error "sugar macro DICT_REMOVE_OBJECT_FOR_KEY leaked into <oop/oop.h>"
#endif
#ifdef DICT_REMOVE_ALL_OBJECTS
#error "sugar macro DICT_REMOVE_ALL_OBJECTS leaked into <oop/oop.h>"
#endif
#ifdef DICT_ALL_KEYS
#error "sugar macro DICT_ALL_KEYS leaked into <oop/oop.h>"
#endif
#ifdef STRING_LENGTH
#error "sugar macro STRING_LENGTH leaked into <oop/oop.h>"
#endif
#ifdef STRING_BYTE_AT
#error "sugar macro STRING_BYTE_AT leaked into <oop/oop.h>"
#endif
#ifdef STRING_APPEND_STRING
#error "sugar macro STRING_APPEND_STRING leaked into <oop/oop.h>"
#endif
#ifdef POOL_NEW
#error "sugar macro POOL_NEW leaked into <oop/oop.h>"
#endif
#ifdef POOL_DRAIN
#error "sugar macro POOL_DRAIN leaked into <oop/oop.h>"
#endif

static void test_core_header_exposes_runtime_without_sugar(void) {
    oop_runtime_init();
    TEST_ASSERT(object_getClass(Object) != nil);
    TEST_ASSERT(sel("hash") != nil);
}

void oop_register_core_header_purity_tests(void) {
    oop_test_add("core_header_purity_no_sugar_macros",
                 test_core_header_exposes_runtime_without_sugar, 0);
}

cmake_minimum_required(VERSION 3.20)
project(oop_c C)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

file(GLOB OOP_SOURCES CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/src/core/*.c"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/stdlib/*.c")
file(GLOB OOP_TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.c")
file(GLOB OOP_SUGAR_TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/sugar/*.c")
file(GLOB OOP_BENCH_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/bench/*.c")

add_library(oop STATIC ${OOP_SOURCES})
target_include_directories(oop PUBLIC include PRIVATE src)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(oop PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

enable_testing()

add_executable(oop_tests ${OOP_TEST_SOURCES})
target_link_libraries(oop_tests PRIVATE oop)
target_include_directories(oop_tests PRIVATE tests)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(oop_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME oop_tests COMMAND oop_tests)

add_executable(oop_sugar_tests ${OOP_SUGAR_TEST_SOURCES} "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_harness.c")
target_link_libraries(oop_sugar_tests PRIVATE oop)
target_include_directories(oop_sugar_tests PRIVATE tests)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(oop_sugar_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME oop_sugar_tests COMMAND oop_sugar_tests)

set_tests_properties(oop_tests oop_sugar_tests PROPERTIES RESOURCE_LOCK oop_abort_child_log)

if(OOP_BENCH_SOURCES)
  add_executable(oop_bench ${OOP_BENCH_SOURCES})
  target_link_libraries(oop_bench PRIVATE oop)
  target_include_directories(oop_bench PRIVATE bench)
  if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(oop_bench PRIVATE -Wall -Wextra -Wpedantic -Werror)
  endif()
endif()

add_executable(oop_demo_core examples/person_core_demo.c)
target_link_libraries(oop_demo_core PRIVATE oop)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(oop_demo_core PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME oop_demo_core COMMAND oop_demo_core)

add_executable(oop_demo_sugar examples/person_sugar_demo.c)
target_link_libraries(oop_demo_sugar PRIVATE oop)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(oop_demo_sugar PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME oop_demo_sugar COMMAND oop_demo_sugar)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
  add_custom_target(format
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/quality.py" format
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
  add_custom_target(format-check
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/quality.py" format-check
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
  add_custom_target(lint
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/quality.py" lint
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
  add_custom_target(check-contracts
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/check_contracts.py"
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
endif()

find_package(Doxygen QUIET)
if(DOXYGEN_FOUND)
  add_custom_target(docs
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_SOURCE_DIR}/build/docs"
    COMMAND "${DOXYGEN_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/docs/Doxyfile"
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    COMMENT "Generating Doxygen documentation into build/docs/html")
endif()

cmake_minimum_required(VERSION 3.20)
project(telemetryd LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON) # compile_commands.json for clangd / VS Code IntelliSense

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Debug)
endif()

# -DTD_SANITIZE=address   → AddressSanitizer + UndefinedBehaviorSanitizer
# -DTD_SANITIZE=thread    → ThreadSanitizer
set(TD_SANITIZE "" CACHE STRING "Sanitizer: address, thread, or empty")

add_compile_options(-Wall -Wextra -Wshadow -Wpedantic -fno-omit-frame-pointer)
if(TD_SANITIZE STREQUAL "address")
  add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=undefined)
  add_link_options(-fsanitize=address,undefined)
elseif(TD_SANITIZE STREQUAL "thread")
  add_compile_options(-fsanitize=thread)
  add_link_options(-fsanitize=thread)
elseif(NOT TD_SANITIZE STREQUAL "")
  message(FATAL_ERROR "TD_SANITIZE must be address, thread, or empty")
endif()

find_package(Threads REQUIRED)

# Everything except main() goes in a library, so tests link the same code as the daemon.
add_library(telemetry STATIC
  src/protocol.cpp
  src/metrics.cpp
  src/server.cpp
  src/log.cpp)
target_include_directories(telemetry PUBLIC src)
target_link_libraries(telemetry PUBLIC Threads::Threads)

add_executable(telemetryd src/main.cpp)
target_link_libraries(telemetryd PRIVATE telemetry)

add_executable(telemetry_bench tools/bench.cpp)
target_link_libraries(telemetry_bench PRIVATE Threads::Threads)

enable_testing()
foreach(name protocol bounded_queue metrics server)
  add_executable(test_${name} tests/test_${name}.cpp)
  target_include_directories(test_${name} PRIVATE tests)
  target_link_libraries(test_${name} PRIVATE telemetry)
  add_test(NAME ${name} COMMAND test_${name})
  set_tests_properties(${name} PROPERTIES TIMEOUT 120)
endforeach()

# cmake --build --preset debug --target valgrind
find_program(VALGRIND valgrind)
if(VALGRIND)
  add_custom_target(valgrind
    COMMAND ${VALGRIND} --leak-check=full --show-leak-kinds=definite --errors-for-leak-kinds=definite
            --error-exitcode=99 $<TARGET_FILE:test_protocol>
    COMMAND ${VALGRIND} --leak-check=full --show-leak-kinds=definite --errors-for-leak-kinds=definite
            --error-exitcode=99 $<TARGET_FILE:test_metrics>
    COMMAND ${VALGRIND} --leak-check=full --show-leak-kinds=definite --errors-for-leak-kinds=definite
            --error-exitcode=99 $<TARGET_FILE:test_server>
    DEPENDS test_protocol test_metrics test_server
    COMMENT "Running tests under valgrind memcheck")
endif()

# Host test: which task the crash handling in Communication/uSD_handler.cpp
# stops before the crash report is written.
#
#   cmake -S sw_stm32/tests/crash_handler -B build/crash_handler_test
#   cmake --build build/crash_handler_test
#   ctest --test-dir build/crash_handler_test --output-on-failure
#
# -DFIRMWARE_ROOT=<dir> takes the firmware file from another tree (counter-check).
cmake_minimum_required(VERSION 3.16)
project(crash_handler_test CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_EXTENSIONS ON) # gnu++14

get_filename_component(SW_STM32 "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(FIRMWARE_ROOT "${SW_STM32}" CACHE PATH "tree that holds the firmware sources")

# cut the crash handling (to the end of the file) out of the source
set(SOURCE "${FIRMWARE_ROOT}/Communication/uSD_handler.cpp")
file(READ "${SOURCE}" text)
string(REPLACE "\r" "" text "${text}")
string(FIND "${text}" "\nextern RestrictedTask amok_running_task_killer;" begin)
if(begin LESS 0)
  message(FATAL_ERROR "crash handling not found in ${SOURCE}")
endif()
string(SUBSTRING "${text}" ${begin} -1 text)
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/include/crash_part.cpp" "${text}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${SOURCE}")

add_executable(crash_handler_test crash_handler_test.cpp)
target_include_directories(crash_handler_test PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/include")
target_compile_options(crash_handler_test PRIVATE -Wall -Wno-unused)

enable_testing()
foreach(scenario assert_in_interrupt assert_in_interrupt_sd_task
    exception exception_in_sd_task watchdog_wild_task watchdog_idle)
  add_test(NAME ${scenario} COMMAND crash_handler_test ${scenario})
  set_tests_properties(${scenario} PROPERTIES TIMEOUT 10)
endforeach()

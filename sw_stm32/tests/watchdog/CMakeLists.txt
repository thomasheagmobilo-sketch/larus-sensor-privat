# Host test: Core/Src/watchdog_handler.cpp (reset after a crash, SD card insertion).
#
#   cmake -S sw_stm32/tests/watchdog -B build/watchdog_test
#   cmake --build build/watchdog_test
#   ctest --test-dir build/watchdog_test --output-on-failure
cmake_minimum_required(VERSION 3.16)
project(watchdog_test CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_EXTENSIONS ON) # gnu++14, as in the firmware build

get_filename_component(SW_STM32 "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)

# copies, so that their includes find the stubs first
configure_file("${SW_STM32}/Core/Src/watchdog_handler.cpp" "${CMAKE_CURRENT_BINARY_DIR}/watchdog_host.cpp" COPYONLY)
configure_file("${SW_STM32}/Core/Inc/watchdog_handler.h" "${CMAKE_CURRENT_BINARY_DIR}/include/watchdog_handler.h" COPYONLY)

add_executable(watchdog_test watchdog_test.cpp "${CMAKE_CURRENT_BINARY_DIR}/watchdog_host.cpp")
target_include_directories(watchdog_test PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/stubs"
  "${CMAKE_CURRENT_BINARY_DIR}/include")
target_compile_options(watchdog_test PRIVATE -Wall)

enable_testing()
foreach(scenario normal crash card_bounce card_inserted card_in_flight)
  add_test(NAME ${scenario} COMMAND watchdog_test ${scenario})
endforeach()

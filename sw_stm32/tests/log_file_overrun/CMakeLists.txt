# Host test: SD card log buffer (Communication/flexible_log_file_implementation.cpp)
# when the card falls behind.
#
#   cmake -S sw_stm32/tests/log_file_overrun -B build/log_file_overrun_test
#   cmake --build build/log_file_overrun_test
#   ctest --test-dir build/log_file_overrun_test --output-on-failure
cmake_minimum_required(VERSION 3.16)
project(log_file_overrun_test CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_EXTENSIONS ON) # gnu++14, as in the firmware build

get_filename_component(SW_STM32 "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(LIB "${SW_STM32}/lib")

# Copies, so that their includes find the stubs first and not the real
# headers next to the originals.
configure_file("${SW_STM32}/Communication/flexible_log_file_implementation.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/flexible_log_file_implementation_host.cpp" COPYONLY)
configure_file("${SW_STM32}/Communication/flexible_log_file_implementation.h"
  "${CMAKE_CURRENT_BINARY_DIR}/include/flexible_log_file_implementation.h" COPYONLY)

add_executable(log_file_overrun_test
  log_file_overrun_test.cpp
  "${CMAKE_CURRENT_BINARY_DIR}/flexible_log_file_implementation_host.cpp"
  "${LIB}/Persistent_Data/flexible_log_file.cpp"
  "${LIB}/Persistent_Data/CRC16_table.cpp")

target_include_directories(log_file_overrun_test PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/stubs"
  "${CMAKE_CURRENT_BINARY_DIR}/include"
  "${LIB}/tests/stubs" # my_assert.h: ASSERT = assert
  "${LIB}/Persistent_Data")
target_compile_options(log_file_overrun_test PRIVATE -Wall)

enable_testing()
foreach(scenario card_keeps_up overrun_high_half overrun_low_half reopen_after_overrun close_with_pending_half stale_signal_new_file)
  add_test(NAME ${scenario} COMMAND log_file_overrun_test ${scenario})
endforeach()

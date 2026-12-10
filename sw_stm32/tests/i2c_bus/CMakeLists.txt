# Host test: I2C driver (Drivers/Custom/i2c.c) with a stuck data line, a
# left-over completion event and a second event of one transfer.
#
#   cmake -S sw_stm32/tests/i2c_bus -B build/i2c_bus_test
#   cmake --build build/i2c_bus_test
#   ctest --test-dir build/i2c_bus_test --output-on-failure
#
# -DFIRMWARE_ROOT=<dir> takes the firmware file from another tree (counter-check).
cmake_minimum_required(VERSION 3.16)
project(i2c_bus_test C CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_EXTENSIONS ON) # gnu++14

get_filename_component(SW_STM32 "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(FIRMWARE_ROOT "${SW_STM32}" CACHE PATH "tree that holds the firmware sources")

# copies, so that their includes find the stubs first
configure_file("${FIRMWARE_ROOT}/Drivers/Custom/i2c.c" "${CMAKE_CURRENT_BINARY_DIR}/include/i2c_host.c" COPYONLY)
configure_file("${FIRMWARE_ROOT}/Drivers/Custom/i2c.h" "${CMAKE_CURRENT_BINARY_DIR}/include/i2c.h" COPYONLY)

add_executable(i2c_bus_test i2c_bus_test.cpp "${CMAKE_CURRENT_BINARY_DIR}/include/i2c_host.c")
target_include_directories(i2c_bus_test PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/stubs"
  "${CMAKE_CURRENT_BINARY_DIR}/include")
target_compile_options(i2c_bus_test PRIVATE -Wall -Wno-unused -Wno-maybe-uninitialized)

enable_testing()
foreach(scenario normal stuck_line_init stuck_line_read late_completion stale_completion second_event)
  add_test(NAME ${scenario} COMMAND i2c_bus_test ${scenario})
  set_tests_properties(${scenario} PROPERTIES TIMEOUT 10)
endforeach()

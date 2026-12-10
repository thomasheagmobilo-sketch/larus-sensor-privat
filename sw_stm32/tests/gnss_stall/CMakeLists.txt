# Host test: main loop of Communication/communicator.cpp - GNSS data stops
# (navigator must be told) and the D-GNSS flag with a second receiver.
#
#   cmake -S sw_stm32/tests/gnss_stall -B build/gnss_stall_test
#   cmake --build build/gnss_stall_test
#   ctest --test-dir build/gnss_stall_test --output-on-failure
#
# -DFIRMWARE_ROOT=<dir> takes the firmware file from another tree (counter-check).
cmake_minimum_required(VERSION 3.16)
project(gnss_stall_test CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_EXTENSIONS ON) # gnu++14, as in the firmware build

get_filename_component(SW_STM32 "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(FIRMWARE_ROOT "${SW_STM32}" CACHE PATH "tree that holds the firmware sources")

# a copy, so that its includes find the stubs first
configure_file("${FIRMWARE_ROOT}/Communication/communicator.cpp" "${CMAKE_CURRENT_BINARY_DIR}/include/communicator_host.cpp" COPYONLY)

add_executable(gnss_stall_test gnss_stall_test.cpp)
target_include_directories(gnss_stall_test PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/stubs"
  "${CMAKE_CURRENT_BINARY_DIR}/include")
target_compile_options(gnss_stall_test PRIVATE -Wall -Wno-unused -Wno-attributes -Wno-switch)

enable_testing()
foreach(scenario stall short_gap recovers second_receiver_lost)
  add_test(NAME ${scenario} COMMAND gnss_stall_test ${scenario})
endforeach()

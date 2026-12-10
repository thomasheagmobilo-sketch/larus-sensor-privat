# Host test: second GNSS receiver (Communication/D_GNSS_driver.cpp).
#
#   cmake -S sw_stm32/tests/second_gnss -B build/second_gnss_test
#   cmake --build build/second_gnss_test
#   ctest --test-dir build/second_gnss_test --output-on-failure
cmake_minimum_required(VERSION 3.16)
project(second_gnss_test CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_EXTENSIONS ON) # gnu++14, as in the firmware build

get_filename_component(SW_STM32 "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)

# a copy, so that its includes find the stubs first
configure_file("${SW_STM32}/Communication/D_GNSS_driver.cpp" "${CMAKE_CURRENT_BINARY_DIR}/include/d_gnss_host.cpp" COPYONLY)

add_executable(second_gnss_test second_gnss_test.cpp)
target_include_directories(second_gnss_test PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/stubs"
  "${CMAKE_CURRENT_BINARY_DIR}/include")
target_compile_options(second_gnss_test PRIVATE -Wall -Wno-unused-variable)

enable_testing()
foreach(scenario receiving goes_silent never_starts recovers)
  add_test(NAME ${scenario} COMMAND second_gnss_test ${scenario})
endforeach()

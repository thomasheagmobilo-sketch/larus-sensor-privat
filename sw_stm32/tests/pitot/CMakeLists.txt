# Host test: airspeed sensor read errors (Drivers/Custom/i2c1_sensors.cpp).
#
#   cmake -S sw_stm32/tests/pitot -B build/pitot_test
#   cmake --build build/pitot_test
#   ctest --test-dir build/pitot_test --output-on-failure
cmake_minimum_required(VERSION 3.16)
project(pitot_test CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_EXTENSIONS ON) # gnu++14, as in the firmware build

get_filename_component(SW_STM32 "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)

# a copy, so that its includes find the stubs first
configure_file("${SW_STM32}/Drivers/Custom/i2c1_sensors.cpp" "${CMAKE_CURRENT_BINARY_DIR}/include/pitot_host.cpp" COPYONLY)

add_executable(pitot_test pitot_test.cpp)
target_include_directories(pitot_test PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/stubs"
  "${CMAKE_CURRENT_BINARY_DIR}/include")
target_compile_options(pitot_test PRIVATE -Wall)

enable_testing()
foreach(scenario single_error dead_sensor recovers)
  add_test(NAME ${scenario} COMMAND pitot_test ${scenario})
endforeach()

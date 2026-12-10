# Host test: settings received over CAN (Communication/CAN_listener.cpp).
#
#   cmake -S sw_stm32/tests/can_listener -B build/can_listener_test
#   cmake --build build/can_listener_test
#   ctest --test-dir build/can_listener_test --output-on-failure
cmake_minimum_required(VERSION 3.16)
project(can_listener_test CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_EXTENSIONS ON) # gnu++14, as in the firmware build

get_filename_component(SW_STM32 "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)

# a copy, so that its includes find the stubs first
configure_file("${SW_STM32}/Communication/CAN_listener.cpp" "${CMAKE_CURRENT_BINARY_DIR}/include/can_listener_host.cpp" COPYONLY)

add_executable(can_listener_test can_listener_test.cpp)
target_include_directories(can_listener_test PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/stubs"
  "${CMAKE_CURRENT_BINARY_DIR}/include")
target_compile_options(can_listener_test PRIVATE -Wall -Wno-unused-variable)

enable_testing()
foreach(scenario full_frames short_frames not_finite tilt_angle tilt_in_flight denormal)
  add_test(NAME ${scenario} COMMAND can_listener_test ${scenario})
endforeach()

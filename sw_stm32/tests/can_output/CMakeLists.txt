# Host test: values of the CAN datagrams (lib/Output_Formatter/CAN_output.cpp)
#
#   cmake -S sw_stm32/tests/can_output -B build/can_output_test
#   cmake --build build/can_output_test
#   ctest --test-dir build/can_output_test --output-on-failure
cmake_minimum_required(VERSION 3.16)
project(can_output_test CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_EXTENSIONS ON)

get_filename_component(LIB "${CMAKE_CURRENT_SOURCE_DIR}/../../lib" ABSOLUTE)

add_executable(can_output_test can_output_test.cpp "${LIB}/Output_Formatter/CAN_output.cpp")
target_include_directories(can_output_test PRIVATE
  "${LIB}/tests/stubs" "${LIB}/Output_Formatter" "${LIB}/NAV_Algorithms"
  "${LIB}/Generic_Algorithms" "${LIB}/Persistent_Data" "${LIB}/ARM_math")

enable_testing()
add_test(NAME can_output COMMAND can_output_test)

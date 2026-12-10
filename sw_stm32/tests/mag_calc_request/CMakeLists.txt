# Host test: hand-over of the compass calculation from the 100 Hz task to the
# calculator task (Communication/magnetic_matrix_calculator.cpp).
#
#   cmake -S sw_stm32/tests/mag_calc_request -B build/mag_calc_request_test
#   cmake --build build/mag_calc_request_test
#   ctest --test-dir build/mag_calc_request_test --output-on-failure
#
# -DFIRMWARE_ROOT=<dir> takes the firmware file from another tree (counter-check).
cmake_minimum_required(VERSION 3.16)
project(mag_calc_request_test CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_EXTENSIONS ON) # gnu++14, as in the firmware build

get_filename_component(SW_STM32 "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(FIRMWARE_ROOT "${SW_STM32}" CACHE PATH "tree that holds the firmware sources")

# a copy, so that its includes find the stubs first
configure_file("${FIRMWARE_ROOT}/Communication/magnetic_matrix_calculator.cpp" "${CMAKE_CURRENT_BINARY_DIR}/include/mag_calc_host.cpp" COPYONLY)

add_executable(mag_calc_request_test mag_calc_request_test.cpp)
target_include_directories(mag_calc_request_test PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/stubs"
  "${CMAKE_CURRENT_BINARY_DIR}/include")
target_compile_options(mag_calc_request_test PRIVATE -Wall -Wno-unused -Wno-attributes)

enable_testing()
foreach(scenario calculator_busy hand_over)
  add_test(NAME ${scenario} COMMAND mag_calc_request_test ${scenario})
endforeach()

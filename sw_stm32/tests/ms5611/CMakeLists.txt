# Host test: barometer driver (Drivers/Custom/ms5611.cpp).
#
#   cmake -S sw_stm32/tests/ms5611 -B build/ms5611_test
#   cmake --build build/ms5611_test
#   ctest --test-dir build/ms5611_test --output-on-failure
cmake_minimum_required(VERSION 3.16)
project(ms5611_test CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_EXTENSIONS ON) # gnu++14, as in the firmware build

get_filename_component(SW_STM32 "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)

# copies, so that the includes find the stubs first
configure_file("${SW_STM32}/Drivers/Custom/ms5611.cpp" "${CMAKE_CURRENT_BINARY_DIR}/include/ms5611_host.cpp" COPYONLY)
configure_file("${SW_STM32}/Drivers/Custom/ms5611.h" "${CMAKE_CURRENT_BINARY_DIR}/include/ms5611.h" COPYONLY)

add_executable(ms5611_test ms5611_test.cpp)
target_include_directories(ms5611_test PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/stubs"
  "${CMAKE_CURRENT_BINARY_DIR}/include")
target_compile_options(ms5611_test PRIVATE -Wall)

enable_testing()
foreach(scenario datasheet prom_read_error bad_crc range)
  add_test(NAME ${scenario} COMMAND ms5611_test ${scenario})
endforeach()

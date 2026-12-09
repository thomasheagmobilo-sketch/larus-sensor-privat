# Host test: length check of a WLAN link request before its payload is
# received (wlan_link_rx_length() in Communication/wlan_link_handler.h).
#
#   cmake -S sw_stm32/tests/wlan_rx_length -B build/wlan_rx_length_test
#   cmake --build build/wlan_rx_length_test
#   ctest --test-dir build/wlan_rx_length_test --output-on-failure
cmake_minimum_required(VERSION 3.16)
project(wlan_rx_length_test CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_EXTENSIONS ON) # gnu++14, as in the firmware build

get_filename_component(SW_STM32 "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)

add_executable(wlan_rx_length_test wlan_rx_length_test.cpp)
target_include_directories(wlan_rx_length_test PRIVATE "${SW_STM32}/Communication")
target_compile_options(wlan_rx_length_test PRIVATE -Wall)

enable_testing()
add_test(NAME wlan_rx_length COMMAND wlan_rx_length_test)

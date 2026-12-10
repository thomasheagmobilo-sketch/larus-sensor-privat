# Host test: "get setting" over CAN (Communication/CAN_listener.cpp) for a value
# that is not in the EEPROM must not end the listener task.
#
#   cmake -S sw_stm32/tests/can_config_read -B build/can_config_read_test
#   cmake --build build/can_config_read_test
#   ctest --test-dir build/can_config_read_test --output-on-failure
#
# -DFIRMWARE_ROOT=<dir> takes the firmware file from another tree (counter-check).
cmake_minimum_required(VERSION 3.16)
project(can_config_read_test CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_EXTENSIONS ON) # gnu++14, as in the firmware build

get_filename_component(SW_STM32 "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(FIRMWARE_ROOT "${SW_STM32}" CACHE PATH "tree that holds the firmware sources")

# a copy, so that its includes find the stubs first
configure_file("${FIRMWARE_ROOT}/Communication/CAN_listener.cpp" "${CMAKE_CURRENT_BINARY_DIR}/include/can_listener_host.cpp" COPYONLY)

add_executable(can_config_read_test can_config_read_test.cpp)
target_include_directories(can_config_read_test PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/stubs"
  "${CMAKE_CURRENT_BINARY_DIR}/include")
target_compile_options(can_config_read_test PRIVATE -Wall -Wno-unused-variable)

enable_testing()
foreach(scenario stored never_stored all_never_stored)
  add_test(NAME ${scenario} COMMAND can_config_read_test ${scenario})
  set_tests_properties(${scenario} PROPERTIES TIMEOUT 10)
endforeach()

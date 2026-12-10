# Host test: the transmit side of the CAN driver (Drivers/Custom/candriver.cpp,
# candriver.h): a burst longer than the queue (cb26915) and no outdated frames
# after the 10 s pause that follows a bus error (3d2c06b).
#
#   cmake -S sw_stm32/tests/can_tx_queue -B build/can_tx_queue_test
#   cmake --build build/can_tx_queue_test
#   ctest --test-dir build/can_tx_queue_test --output-on-failure
#
# -DFIRMWARE_ROOT=<dir> takes the firmware files from another tree (counter-check).
cmake_minimum_required(VERSION 3.16)
project(can_tx_queue_test CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_EXTENSIONS ON) # gnu++14, as in the firmware build

get_filename_component(default_sw "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(SW_STM32 "${default_sw}" CACHE PATH "sw_stm32 directory of the repository")
set(FIRMWARE_ROOT "${SW_STM32}" CACHE PATH "tree that holds the firmware sources")

# copies, so that their includes find the stubs first
configure_file("${FIRMWARE_ROOT}/Drivers/Custom/candriver.cpp" "${CMAKE_CURRENT_BINARY_DIR}/include/candriver_host.cpp" COPYONLY)
configure_file("${FIRMWARE_ROOT}/Drivers/Custom/candriver.h" "${CMAKE_CURRENT_BINARY_DIR}/include/candriver.h" COPYONLY)

add_executable(can_tx_queue_test can_tx_queue_test.cpp
  "${CMAKE_CURRENT_BINARY_DIR}/include/candriver_host.cpp")
target_include_directories(can_tx_queue_test PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/stubs"
  "${CMAKE_CURRENT_BINARY_DIR}/include"
  "${SW_STM32}/lib/Output_Formatter")
target_compile_options(can_tx_queue_test PRIVATE -Wall -Wno-unused -Wno-attributes)

enable_testing()
foreach(scenario burst burst_busy_bus stuck_bus error_while_waiting
		 no_old_frames repeated_errors error_while_queueing replug_in_pause)
  add_test(NAME ${scenario} COMMAND can_tx_queue_test ${scenario})
  set_tests_properties(${scenario} PROPERTIES TIMEOUT 20)
endforeach()

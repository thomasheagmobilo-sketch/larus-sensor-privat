# Host test: more CAN frames than the queues can take - RX interrupt
# (Drivers/Custom/candriver.cpp) and distributor (CAN_distributor.cpp).
#
#   cmake -S sw_stm32/tests/can_rx_overflow -B build/can_rx_overflow_test
#   cmake --build build/can_rx_overflow_test
#   ctest --test-dir build/can_rx_overflow_test --output-on-failure
#
# -DFIRMWARE_ROOT=<dir> takes the firmware files from another tree (counter-check).
cmake_minimum_required(VERSION 3.16)
project(can_rx_overflow_test CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_EXTENSIONS ON) # gnu++14, as in the firmware build

get_filename_component(SW_STM32 "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(FIRMWARE_ROOT "${SW_STM32}" CACHE PATH "tree that holds the firmware sources")

configure_file("${FIRMWARE_ROOT}/Drivers/Custom/CAN_distributor.cpp" "${CMAKE_CURRENT_BINARY_DIR}/include/distributor_host.cpp" COPYONLY)

# cut the receive interrupt handler out of the driver
file(READ "${FIRMWARE_ROOT}/Drivers/Custom/candriver.cpp" text)
string(FIND "${text}" "extern \"C\" void CAN1_RX0_IRQHandler" begin)
string(FIND "${text}" "extern \"C\" void CAN1_TX_IRQHandler" end)
if(begin LESS 0 OR end LESS 0)
  message(FATAL_ERROR "CAN1_RX0_IRQHandler not found")
endif()
math(EXPR length "${end} - ${begin}")
string(SUBSTRING "${text}" ${begin} ${length} text)
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/include/rx_isr.inc" "${text}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${FIRMWARE_ROOT}/Drivers/Custom/candriver.cpp")

add_executable(can_rx_overflow_test can_rx_overflow_test.cpp)
target_include_directories(can_rx_overflow_test PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/stubs"
  "${CMAKE_CURRENT_BINARY_DIR}/include")
target_compile_options(can_rx_overflow_test PRIVATE -Wall -Wno-unused)

enable_testing()
foreach(scenario rx_interrupt distributor)
  add_test(NAME ${scenario} COMMAND can_rx_overflow_test ${scenario})
endforeach()

# Host test: reception on UART1 (NMEA input) and UART6 (Bluetooth):
# full receive queue, overrun error, byte arriving while a transmit call holds
# the HAL lock (Drivers/Custom/usart_1_driver.cpp, uart6.cpp).
#
#   cmake -S sw_stm32/tests/serial_rx -B build/serial_rx_test
#   cmake --build build/serial_rx_test
#   ctest --test-dir build/serial_rx_test --output-on-failure
#
# -DFIRMWARE_ROOT=<dir> takes the firmware files from another tree (counter-check).
cmake_minimum_required(VERSION 3.16)
project(serial_rx_test CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_EXTENSIONS ON) # gnu++14, as in the firmware build

get_filename_component(SW_STM32 "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(FIRMWARE_ROOT "${SW_STM32}" CACHE PATH "tree that holds the firmware sources")

# copies, so that their includes find the stubs first
foreach(file usart_1_driver.cpp usart_1_driver.h uart6.cpp uart6.h)
  configure_file("${FIRMWARE_ROOT}/Drivers/Custom/${file}" "${CMAKE_CURRENT_BINARY_DIR}/include/${file}" COPYONLY)
endforeach()

add_executable(serial_rx_test serial_rx_test.cpp
  "${CMAKE_CURRENT_BINARY_DIR}/include/usart_1_driver.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/include/uart6.cpp")
target_include_directories(serial_rx_test PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/stubs"
  "${CMAKE_CURRENT_BINARY_DIR}/include")
target_compile_options(serial_rx_test PRIVATE -Wall -Wno-unused)

enable_testing()
foreach(scenario queue_full_uart1 queue_full_uart6 overrun_uart1 overrun_uart6 during_transmit_uart1 during_transmit_uart6)
  add_test(NAME ${scenario} COMMAND serial_rx_test ${scenario})
endforeach()

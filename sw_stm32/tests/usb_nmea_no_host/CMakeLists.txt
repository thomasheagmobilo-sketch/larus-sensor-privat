# Host test for a683858 and the USB part of 8f38636: the NMEA task
# (Communication/NMEA_Output.cpp) must not use the USB class data when no
# computer has configured the device, also if the cable is pulled between the
# check and the transmission. Uses the stubs of tests/imu_stall.
#
#   cmake -S sw_stm32/tests/usb_nmea_no_host -B build/usb_nmea_no_host_test
#   cmake --build build/usb_nmea_no_host_test
#   ctest --test-dir build/usb_nmea_no_host_test --output-on-failure
#
# -DFIRMWARE_ROOT=<dir> takes the firmware files from another tree (counter-check).
# -DSW_STM32=<dir> if this directory is not in sw_stm32/tests.
cmake_minimum_required(VERSION 3.16)
project(usb_nmea_no_host_test CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_EXTENSIONS ON)

get_filename_component(default_sw_stm32 "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(SW_STM32 "${default_sw_stm32}" CACHE PATH "sw_stm32 directory (stubs, lib)")
set(FIRMWARE_ROOT "${SW_STM32}" CACHE PATH "tree that holds the firmware sources")

# a copy, so that its includes find the stubs first
configure_file("${FIRMWARE_ROOT}/Communication/NMEA_Output.cpp" "${CMAKE_CURRENT_BINARY_DIR}/include/nmea_host.cpp" COPYONLY)

add_executable(usb_nmea_no_host_test usb_nmea_no_host_test.cpp
  "${CMAKE_CURRENT_BINARY_DIR}/include/nmea_host.cpp")
target_include_directories(usb_nmea_no_host_test PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${SW_STM32}/tests/imu_stall/stubs"
  "${SW_STM32}/lib/Output_Formatter")
target_compile_options(usb_nmea_no_host_test PRIVATE -Wall -Wno-unused -Wno-attributes)
set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/include/nmea_host.cpp" PROPERTIES
  COMPILE_OPTIONS "-include;${CMAKE_CURRENT_SOURCE_DIR}/usb_host_model.h")

enable_testing()
foreach(scenario computer_connected no_computer unplug_during_send dump_no_computer dump_unplug_during_send)
  add_test(NAME ${scenario} COMMAND usb_nmea_no_host_test ${scenario})
  set_tests_properties(${scenario} PROPERTIES TIMEOUT 20)
endforeach()

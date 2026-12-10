# Host test: the IMU stops delivering - Communication/NMEA_Output.cpp must not
# send attitude, vario and wind any more, xSense/mti1.cpp must report the loss.
#
#   cmake -S sw_stm32/tests/imu_stall -B build/imu_stall_test
#   cmake --build build/imu_stall_test
#   ctest --test-dir build/imu_stall_test --output-on-failure
#
# -DFIRMWARE_ROOT=<dir> takes the firmware files from another tree (counter-check).
cmake_minimum_required(VERSION 3.16)
project(imu_stall_test CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_EXTENSIONS ON)

get_filename_component(SW_STM32 "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(FIRMWARE_ROOT "${SW_STM32}" CACHE PATH "tree that holds the firmware sources")

# copies, so that their includes find the stubs first
configure_file("${FIRMWARE_ROOT}/Communication/NMEA_Output.cpp" "${CMAKE_CURRENT_BINARY_DIR}/include/nmea_host.cpp" COPYONLY)
configure_file("${FIRMWARE_ROOT}/xSense/mti1.cpp" "${CMAKE_CURRENT_BINARY_DIR}/include/mti_host.cpp" COPYONLY)

add_executable(imu_stall_test imu_stall_test.cpp
  "${CMAKE_CURRENT_BINARY_DIR}/include/nmea_host.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/include/mti_host.cpp")
target_include_directories(imu_stall_test PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/stubs"
  "${SW_STM32}/lib/Output_Formatter")
target_compile_options(imu_stall_test PRIVATE -Wall -Wno-unused -Wno-attributes)

enable_testing()
foreach(scenario running stall recovers answers_without_data)
  add_test(NAME ${scenario} COMMAND imu_stall_test ${scenario})
  set_tests_properties(${scenario} PROPERTIES TIMEOUT 20)
endforeach()

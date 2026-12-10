# Host test: no wind sentence ($PLARW) without a position fix (6842a1a, d17ff60).
# Real Drivers/Custom/GNSS.cpp (sets the fix bits from receiver frames), real
# Communication/NMEA_Output.cpp and real lib/Output_Formatter/NMEA_format.cpp.
#
#   cmake -S sw_stm32/tests/nmea_wind_no_fix -B build/nmea_wind_no_fix_test
#   cmake --build build/nmea_wind_no_fix_test
#   ctest --test-dir build/nmea_wind_no_fix_test --output-on-failure
#
# -DFIRMWARE_ROOT=<dir> takes firmware and library from another tree (counter-check).
cmake_minimum_required(VERSION 3.16)
project(nmea_wind_no_fix_test CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_EXTENSIONS ON)

get_filename_component(default_sw "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(SW_STM32 "${default_sw}" CACHE PATH "sw_stm32 directory of the repository")
set(FIRMWARE_ROOT "${SW_STM32}" CACHE PATH "tree that holds the firmware sources")
set(LIB "${FIRMWARE_ROOT}/lib")
set(inc "${CMAKE_CURRENT_BINARY_DIR}/include")

# copies, so that their includes find the stubs first
configure_file("${FIRMWARE_ROOT}/Communication/NMEA_Output.cpp" "${inc}/nmea_host.cpp" COPYONLY)
configure_file("${FIRMWARE_ROOT}/Drivers/Custom/GNSS.cpp" "${inc}/gnss_host.cpp" COPYONLY)
configure_file("${FIRMWARE_ROOT}/Communication/GNSS_driver.h" "${inc}/GNSS_driver.h" COPYONLY)
configure_file("${SW_STM32}/tests/imu_stall/stubs/sim.h" "${inc}/sim.h" COPYONLY)
configure_file("${SW_STM32}/lib/tests/stubs/system_configuration.h" "${inc}/lib_system_configuration.h" COPYONLY)

add_executable(nmea_wind_no_fix_test nmea_wind_no_fix_test.cpp
  "${inc}/nmea_host.cpp" "${inc}/gnss_host.cpp"
  "${LIB}/Output_Formatter/NMEA_format.cpp"
  "${LIB}/Output_Formatter/ascii_support.cpp")
target_include_directories(nmea_wind_no_fix_test PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/stubs"
  "${inc}"
  "${SW_STM32}/lib/tests/stubs"
  "${LIB}/Generic_Algorithms"
  "${LIB}/NAV_Algorithms"
  "${LIB}/Output_Formatter"
  "${LIB}/Persistent_Data"
  "${LIB}/ARM_math")
target_compile_options(nmea_wind_no_fix_test PRIVATE -w)
target_link_libraries(nmea_wind_no_fix_test PRIVATE m)

enable_testing()
foreach(scenario fix never_fix heading_only fix_lost heading_stays garbage silent flapping)
  add_test(NAME ${scenario} COMMAND nmea_wind_no_fix_test ${scenario})
  set_tests_properties(${scenario} PROPERTIES TIMEOUT 20)
endforeach()

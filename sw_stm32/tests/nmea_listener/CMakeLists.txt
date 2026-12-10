# Host test: commands received on UART1 (Communication/NMEA_listener.cpp).
#
#   cmake -S sw_stm32/tests/nmea_listener -B build/nmea_listener_test
#   cmake --build build/nmea_listener_test
#   ctest --test-dir build/nmea_listener_test --output-on-failure
cmake_minimum_required(VERSION 3.16)
project(nmea_listener_test CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_EXTENSIONS ON)

get_filename_component(SW_STM32 "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(LIB "${SW_STM32}/lib")

# a copy, so that its includes find the stubs first
configure_file("${SW_STM32}/Communication/NMEA_listener.cpp" "${CMAKE_CURRENT_BINARY_DIR}/NMEA_listener_host.cpp" COPYONLY)

add_executable(nmea_listener_test
  nmea_listener_test.cpp
  "${CMAKE_CURRENT_BINARY_DIR}/NMEA_listener_host.cpp"
  "${LIB}/Output_Formatter/ascii_support.cpp"
  "${LIB}/Output_Formatter/NMEA_format.cpp")

target_include_directories(nmea_listener_test PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/stubs"
  "${LIB}/tests/stubs"
  "${LIB}/Generic_Algorithms"
  "${LIB}/NAV_Algorithms"
  "${LIB}/Output_Formatter"
  "${LIB}/Persistent_Data"
  "${LIB}/ARM_math")
target_compile_options(nmea_listener_test PRIVATE -fsanitize=address,undefined -fno-sanitize-recover)
target_link_options(nmea_listener_test PRIVATE -fsanitize=address,undefined)
target_link_libraries(nmea_listener_test PRIVATE m)

enable_testing()
foreach(scenario values after_cut_sentence non_finite unreadable random)
  add_test(NAME ${scenario} COMMAND nmea_listener_test ${scenario})
endforeach()

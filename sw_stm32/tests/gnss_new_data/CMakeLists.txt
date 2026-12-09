# Host test: when the GNSS driver reports new PVT data
# (GNSS_PVT_data_updated() and the decoders in Drivers/Custom/GNSS.cpp).
#
#   cmake -S sw_stm32/tests/gnss_new_data -B build/gnss_new_data_test
#   cmake --build build/gnss_new_data_test
#   ctest --test-dir build/gnss_new_data_test --output-on-failure
cmake_minimum_required(VERSION 3.16)
project(gnss_new_data_test CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_EXTENSIONS ON) # gnu++14, as in the firmware build

get_filename_component(SW_STM32 "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(LIB "${SW_STM32}/lib")

# Copies, so that their includes find the stubs first and not the real
# headers next to the originals.
configure_file("${SW_STM32}/Drivers/Custom/GNSS.cpp" "${CMAKE_CURRENT_BINARY_DIR}/GNSS_host.cpp" COPYONLY)
configure_file("${SW_STM32}/Communication/GNSS_driver.h" "${CMAKE_CURRENT_BINARY_DIR}/include/GNSS_driver.h" COPYONLY)

add_executable(gnss_new_data_test
  gnss_new_data_test.cpp
  "${CMAKE_CURRENT_BINARY_DIR}/GNSS_host.cpp")

target_include_directories(gnss_new_data_test PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/stubs"
  "${CMAKE_CURRENT_BINARY_DIR}/include"
  "${LIB}/tests/stubs"
  "${LIB}/Generic_Algorithms"
  "${LIB}/NAV_Algorithms"
  "${LIB}/Output_Formatter"
  "${LIB}/Persistent_Data"
  "${LIB}/ARM_math")
target_compile_options(gnss_new_data_test PRIVATE -Wall)
target_link_libraries(gnss_new_data_test PRIVATE m)

enable_testing()
foreach(scenario single_receiver pvt_first heading_first dead_gnss)
  add_test(NAME ${scenario} COMMAND gnss_new_data_test ${scenario})
endforeach()

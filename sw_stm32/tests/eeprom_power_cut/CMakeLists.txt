# Host test: power cuts during writes, page swap and start-up recovery of the
# EEPROM emulation (EEPROM_data_file_implementation.cpp and the lib file
# system). The flash is a memory area at the STM32 addresses. Linux only.
#
#   cmake -S sw_stm32/tests/eeprom_power_cut -B build/eeprom_test
#   cmake --build build/eeprom_test
#   ctest --test-dir build/eeprom_test --output-on-failure
cmake_minimum_required(VERSION 3.16)
project(eeprom_power_cut_test CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_EXTENSIONS ON) # gnu++14, as in the firmware build

get_filename_component(SW_STM32 "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)

# cut the page swap and the start-up routine out of the firmware file
set(file Drivers/Custom/EEPROM_data_file_implementation.cpp)
file(READ "${SW_STM32}/${file}" text)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${SW_STM32}/${file}")
function(cut from to out)
  string(FIND "${text}" "${from}" begin)
  string(FIND "${text}" "${to}" end)
  if(begin LESS 0 OR end LESS 0)
    message(FATAL_ERROR "marker '${from}' or '${to}' not found")
  endif()
  math(EXPR length "${end} - ${begin}")
  string(SUBSTRING "${text}" ${begin} ${length} part)
  file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/include/${out}" "${part}")
endfunction()
cut("bool file_system_page_swap( void)" "bool write_EEPROM_value (" page_swap.inc)
cut("void recover_and_initialize_flash( void)" "static void EEPROM_writing_runnable(" startup.inc)

add_executable(eeprom_power_cut_test eeprom_power_cut_test.cpp
  "${SW_STM32}/lib/Persistent_Data/CRC16_table.cpp")
target_include_directories(eeprom_power_cut_test PRIVATE
  "${SW_STM32}/lib/tests/stubs"
  "${SW_STM32}/lib/Persistent_Data"
  "${SW_STM32}/lib/Generic_Algorithms"
  "${SW_STM32}/lib/NAV_Algorithms"
  "${CMAKE_CURRENT_BINARY_DIR}/include")
target_compile_options(eeprom_power_cut_test PRIVATE -O2 -Wall -Wno-unused)

enable_testing()
foreach(scenario write page_swap recovery)
  add_test(NAME ${scenario} COMMAND eeprom_power_cut_test ${scenario})
  set_tests_properties(${scenario} PROPERTIES TIMEOUT 600)
endforeach()

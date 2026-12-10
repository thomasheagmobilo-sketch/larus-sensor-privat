# Host test: EEPROM dump to the SD card, write_EEPROM_dump() of
# Communication/uSD_helpers.cpp (success / failure result).
#
#   cmake -S sw_stm32/tests/eeprom_dump -B build/eeprom_dump_test
#   cmake --build build/eeprom_dump_test
#   ctest --test-dir build/eeprom_dump_test --output-on-failure
#
# -DFIRMWARE_ROOT=<dir> takes the firmware file from another tree (counter-check).
cmake_minimum_required(VERSION 3.16)
project(eeprom_dump_test CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_EXTENSIONS ON) # gnu++14, as in the firmware build

get_filename_component(SW_STM32 "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(FIRMWARE_ROOT "${SW_STM32}" CACHE PATH "tree that holds the firmware sources")

# cut the dump functions out of the firmware file
file(READ "${FIRMWARE_ROOT}/Communication/uSD_helpers.cpp" text)
string(FIND "${text}" "//!< f_write() of buffer .. end" begin)
if(begin LESS 0) # before the fix there was no write_text()
  string(FIND "${text}" "bool write_EEPROM_dump(" begin)
endif()
string(FIND "${text}" "//!< true if the header block holds a firmware image" end)
if(begin LESS 0 OR end LESS 0)
  message(FATAL_ERROR "write_EEPROM_dump() not found")
endif()
math(EXPR length "${end} - ${begin}")
string(SUBSTRING "${text}" ${begin} ${length} text)
string(REPLACE "*(uint16_t *) 0x1fffc000" "host_option_bytes" text "${text}") # no such address here
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/include/dump_part.inc" "${text}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${FIRMWARE_ROOT}/Communication/uSD_helpers.cpp")

add_executable(eeprom_dump_test eeprom_dump_test.cpp)
target_include_directories(eeprom_dump_test PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/stubs"
  "${CMAKE_CURRENT_BINARY_DIR}/include")
target_compile_options(eeprom_dump_test PRIVATE -Wall -Wno-unused -Wno-strict-aliasing)

enable_testing()
foreach(scenario success open_fails write_error short_write close_fails)
  add_test(NAME ${scenario} COMMAND eeprom_dump_test ${scenario})
endforeach()

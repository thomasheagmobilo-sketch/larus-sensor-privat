# Host test: firmware update from the SD card (uSD_helpers.cpp and
# uSD_handler.cpp) with a simulated card, flash and reboots. Linux only.
#
#   cmake -S sw_stm32/tests/firmware_update -B build/firmware_update_test
#   cmake --build build/firmware_update_test
#   ctest --test-dir build/firmware_update_test --output-on-failure
cmake_minimum_required(VERSION 3.16)
project(firmware_update_test CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_EXTENSIONS ON) # gnu++14, as in the firmware build

get_filename_component(SW_STM32 "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)

# cut the update functions out of the two firmware files
function(cut file from to out)
  file(READ "${SW_STM32}/${file}" text)
  string(FIND "${text}" "${from}" begin)
  if(begin LESS 0)
    message(FATAL_ERROR "marker '${from}' not found in ${file}")
  endif()
  string(SUBSTRING "${text}" ${begin} -1 text)
  if(NOT "${to}" STREQUAL "")
    string(FIND "${text}" "${to}" end)
    if(end LESS 0)
      message(FATAL_ERROR "marker '${to}' not found in ${file}")
    endif()
    string(SUBSTRING "${text}" 0 ${end} text)
  endif()
  # what the host cannot execute
  string(REPLACE "*( ( volatile uint32_t * ) 0xe000ed94 ) = 0;" "" text "${text}")
  string(REPLACE "__asm volatile ( \"dsb\" ::: \"memory\" );" "" text "${text}")
  string(REPLACE "__asm volatile ( \"isb\" );" "" text "${text}")
  string(REPLACE "copy_function_address();" "(void) copy_function_address; host_copy_routine();" text "${text}")
  file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/include/${out}" "${text}")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${SW_STM32}/${file}")
endfunction()

cut(Communication/uSD_handler.cpp "bool staged_image_crc_is_valid (const uint8_t *staged)\n{"
    "//!< this executable takes care of all uSD reading and writing" boot_part.inc)
cut(Communication/uSD_helpers.cpp "//!< true if the header block holds a firmware image" "" staging_part.inc)

add_executable(firmware_update_test firmware_update_test.cpp)
target_include_directories(firmware_update_test PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/stubs"
  "${CMAKE_CURRENT_BINARY_DIR}/include")
target_compile_options(firmware_update_test PRIVATE -Wall -Wno-unused -Wno-attributes)

enable_testing()
foreach(scenario normal second_update copy_rejects program_error too_big truncated)
  add_test(NAME ${scenario} COMMAND firmware_update_test ${scenario})
  set_tests_properties(${scenario} PROPERTIES TIMEOUT 60)
endforeach()

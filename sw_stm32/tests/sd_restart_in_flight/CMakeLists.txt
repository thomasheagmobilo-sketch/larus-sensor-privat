# Host test for 00e1a6f (and the follow-up 2b83cbc): the SD card in flight.
#   sd_restart_in_flight_test   Communication/uSD_handler.cpp
#   update_priority_test        CRC check of a staged update (uSD_helpers.cpp)
#   wlan_card_gone_test         Communication/wlan_link_handler.cpp
# Uses the stubs of the neighbouring tests logging_resume, firmware_update and
# wlan_link. Linux only (maps the flash at its fixed address).
#
#   cmake -S sw_stm32/tests/sd_restart_in_flight -B build/sd_restart_in_flight_test
#   cmake --build build/sd_restart_in_flight_test
#   ctest --test-dir build/sd_restart_in_flight_test --output-on-failure
#
# -DFIRMWARE_ROOT=<dir> takes the firmware files from another tree (counter-check).
# -DSW_STM32=<dir> if this directory is not in sw_stm32/tests.
cmake_minimum_required(VERSION 3.16)
project(sd_restart_in_flight_test CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_EXTENSIONS ON)

get_filename_component(default_sw_stm32 "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(SW_STM32 "${default_sw_stm32}" CACHE PATH "sw_stm32 directory (stubs, lib)")
set(FIRMWARE_ROOT "${SW_STM32}" CACHE PATH "tree that holds the firmware sources")
set(LIB "${SW_STM32}/lib")
set(TESTS "${SW_STM32}/tests")
set(COMM "${FIRMWARE_ROOT}/Communication")

enable_testing()
function(scenarios target)
  foreach(scenario ${ARGN})
    add_test(NAME ${scenario} COMMAND ${target} ${scenario})
    set_tests_properties(${scenario} PROPERTIES TIMEOUT 20)
  endforeach()
endfunction()

# --- the logger task -------------------------------------------------------
file(READ "${COMM}/uSD_handler.cpp" source)
string(REGEX REPLACE "__asm volatile[^;]*;" ";" source "${source}")
string(REPLACE "__get_IPSR()" "host_get_IPSR()" source "${source}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/handler/uSD_handler_host.cpp" "${source}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${COMM}/uSD_handler.cpp")
foreach(header uSD_handler.h uSD_helpers.h fatfs_access.h)
  configure_file("${COMM}/${header}" "${CMAKE_CURRENT_BINARY_DIR}/handler/${header}" COPYONLY)
endforeach()
add_executable(sd_restart_in_flight_test sd_restart_in_flight_test.cpp
  "${CMAKE_CURRENT_BINARY_DIR}/handler/uSD_handler_host.cpp"
  "${LIB}/Output_Formatter/ascii_support.cpp")
target_include_directories(sd_restart_in_flight_test PRIVATE
  "${TESTS}/logging_resume/stubs"
  "${CMAKE_CURRENT_BINARY_DIR}/handler"
  "${LIB}/tests/stubs" "${LIB}/Generic_Algorithms" "${LIB}/NAV_Algorithms"
  "${LIB}/Output_Formatter" "${LIB}/Persistent_Data" "${LIB}/ARM_math"
  "${SW_STM32}/Core/Inc")
target_compile_options(sd_restart_in_flight_test PRIVATE -Wall -Wno-int-to-pointer-cast)
target_link_libraries(sd_restart_in_flight_test PRIVATE m)
scenarios(sd_restart_in_flight_test
  paused_glitch_in_flight full_card_glitch_in_flight wlan_busy_card_swap_in_flight
  pulled_stays_out_in_flight card_swap_on_ground no_lock_during_card_init
  takeoff_while_waiting_for_card)

# --- the update check ------------------------------------------------------
function(cut file from to out)
  file(READ "${FIRMWARE_ROOT}/${file}" text)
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
  file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/update/${out}" "${text}")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${FIRMWARE_ROOT}/${file}")
endfunction()
cut(Communication/uSD_handler.cpp "bool staged_image_crc_is_valid (const uint8_t *staged)\n{"
    "//!< Set by read_software_update()" crc_part.inc)
cut(Communication/uSD_helpers.cpp "//!< true if the header block holds a firmware image" "" staging_part.inc)
add_executable(update_priority_test update_priority_test.cpp)
target_include_directories(update_priority_test PRIVATE
  "${TESTS}/firmware_update/stubs" "${CMAKE_CURRENT_BINARY_DIR}/update")
target_compile_options(update_priority_test PRIVATE -Wall -Wno-unused -Wno-attributes)
scenarios(update_priority_test update_crc_below_watchdog)

# --- the WLAN task ---------------------------------------------------------
foreach(file wlan_link_handler.cpp wlan_link_handler.h wlan_link_protocol.cpp wlan_link_protocol.h
    fatfs_access.cpp fatfs_access.h)
  configure_file("${COMM}/${file}" "${CMAKE_CURRENT_BINARY_DIR}/wlan/${file}" COPYONLY)
endforeach()
add_executable(wlan_card_gone_test wlan_card_gone_test.cpp
  "${CMAKE_CURRENT_BINARY_DIR}/wlan/wlan_link_handler.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/wlan/wlan_link_protocol.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/wlan/fatfs_access.cpp")
target_include_directories(wlan_card_gone_test PRIVATE
  "${TESTS}/wlan_link/stubs" "${CMAKE_CURRENT_BINARY_DIR}/wlan" "${TESTS}/wlan_link")
target_compile_options(wlan_card_gone_test PRIVATE -Wall -Wno-unused -Wno-attributes -Wno-write-strings)
scenarios(wlan_card_gone_test list_card_gone download_card_gone upload_card_gone delete_card_gone format_card_gone)

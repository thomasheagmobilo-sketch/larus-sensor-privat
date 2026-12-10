# Host test: WLAN link sessions (Communication/wlan_link_handler.cpp) - no hang,
# no SD lock left behind (the flight logger needs it), no restart in flight.
#
#   cmake -S sw_stm32/tests/wlan_link -B build/wlan_link_test
#   cmake --build build/wlan_link_test
#   ctest --test-dir build/wlan_link_test --output-on-failure
#
# -DFIRMWARE_ROOT=<dir> takes the firmware files from another tree (counter-check).
cmake_minimum_required(VERSION 3.16)
project(wlan_link_test CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_EXTENSIONS ON)

get_filename_component(SW_STM32 "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(FIRMWARE_ROOT "${SW_STM32}" CACHE PATH "tree that holds the firmware sources")

# copies, so that their includes find the stubs first
foreach(file wlan_link_handler.cpp wlan_link_handler.h wlan_link_protocol.cpp wlan_link_protocol.h
    fatfs_access.cpp fatfs_access.h)
  configure_file("${FIRMWARE_ROOT}/Communication/${file}" "${CMAKE_CURRENT_BINARY_DIR}/include/${file}" COPYONLY)
endforeach()

add_executable(wlan_link_test wlan_link_test.cpp
  "${CMAKE_CURRENT_BINARY_DIR}/include/wlan_link_handler.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/include/wlan_link_protocol.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/include/fatfs_access.cpp")
target_include_directories(wlan_link_test PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/stubs"
  "${CMAKE_CURRENT_BINARY_DIR}/include")
target_compile_options(wlan_link_test PRIVATE -Wall -Wno-unused -Wno-attributes -Wno-write-strings)

enable_testing()
foreach(scenario upload download
    takeoff_during_upload upload_sync_error
    empty_file_download download_begin_repeated
    abandoned_upload_with_polling abandoned_download_with_polling
    broken_header delete_logger_directory
    format_in_flight delete_in_flight format_paused_stuck_airborne)
  add_test(NAME ${scenario} COMMAND wlan_link_test ${scenario})
  set_tests_properties(${scenario} PROPERTIES TIMEOUT 20)
endforeach()

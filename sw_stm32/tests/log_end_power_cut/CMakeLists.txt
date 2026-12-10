# Host test for 29fcd06: how much of the log is lost if the power fails. The
# real logger task (uSD_handler.cpp) and the real log buffer
# (flexible_log_file_implementation.cpp) with the firmware's sync factor and
# buffer size, on a card whose directory entry changes only with f_sync() or
# f_close(). Uses the stubs of tests/logging_resume where they fit. Linux only.
#
#   cmake -S sw_stm32/tests/log_end_power_cut -B build/log_end_power_cut_test
#   cmake --build build/log_end_power_cut_test
#   ctest --test-dir build/log_end_power_cut_test --output-on-failure
#
# -DFIRMWARE_ROOT=<dir> takes the firmware files from another tree (counter-check).
# -DSW_STM32=<dir> if this directory is not in sw_stm32/tests.
cmake_minimum_required(VERSION 3.16)
project(log_end_power_cut_test CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_EXTENSIONS ON) # gnu++14, as in the firmware build

get_filename_component(default_sw_stm32 "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(SW_STM32 "${default_sw_stm32}" CACHE PATH "sw_stm32 directory (stubs, lib)")
set(FIRMWARE_ROOT "${SW_STM32}" CACHE PATH "tree that holds the firmware sources")
set(LIB "${SW_STM32}/lib")
set(COMM "${FIRMWARE_ROOT}/Communication")

# the two values the result depends on, taken from the firmware
function(firmware_value file name out)
  file(STRINGS "${FIRMWARE_ROOT}/${file}" line REGEX "^#define[ \t]+${name}[ \t]+[0-9]+")
  if(NOT line MATCHES "${name}[ \t]+([0-9]+)")
    message(FATAL_ERROR "${name} not found in ${file}")
  endif()
  set(${out} "${CMAKE_MATCH_1}" PARENT_SCOPE)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${FIRMWARE_ROOT}/${file}")
endfunction()
firmware_value(Core/Inc/system_configuration.h U_SD_WRITE_TO_SYNC_FACTOR SYNC_FACTOR)
firmware_value(Communication/uSD_helpers.cpp MEM_BUFSIZE BUFFER_BYTES)
message(STATUS "sync factor ${SYNC_FACTOR}, log buffer ${BUFFER_BYTES} bytes")

# copies, so that their includes find the stubs first
file(READ "${COMM}/uSD_handler.cpp" source)
string(REGEX REPLACE "__asm volatile[^;]*;" ";" source "${source}")
string(REPLACE "__get_IPSR()" "host_get_IPSR()" source "${source}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/include/uSD_handler_host.cpp" "${source}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${COMM}/uSD_handler.cpp")
foreach(file uSD_handler.h uSD_helpers.h fatfs_access.h
    flexible_log_file_implementation.h flexible_log_file_implementation.cpp)
  configure_file("${COMM}/${file}" "${CMAKE_CURRENT_BINARY_DIR}/include/${file}" COPYONLY)
endforeach()

add_executable(log_end_power_cut_test log_end_power_cut_test.cpp
  "${CMAKE_CURRENT_BINARY_DIR}/include/uSD_handler_host.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/include/flexible_log_file_implementation.cpp"
  "${LIB}/Persistent_Data/flexible_log_file.cpp"
  "${LIB}/Persistent_Data/CRC16_table.cpp"
  "${LIB}/Output_Formatter/ascii_support.cpp")
target_include_directories(log_end_power_cut_test PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/stubs"
  "${CMAKE_CURRENT_BINARY_DIR}/include" # real flexible_log_file_implementation.h
  "${SW_STM32}/tests/logging_resume/stubs"
  "${LIB}/tests/stubs" "${LIB}/Generic_Algorithms" "${LIB}/NAV_Algorithms"
  "${LIB}/Output_Formatter" "${LIB}/Persistent_Data" "${LIB}/ARM_math"
  "${SW_STM32}/Core/Inc")
target_compile_definitions(log_end_power_cut_test PRIVATE
  FIRMWARE_SYNC_FACTOR=${SYNC_FACTOR} FIRMWARE_BUFFER_BYTES=${BUFFER_BYTES}
  LIB_CONFIGURATION="${LIB}/tests/stubs/system_configuration.h")
target_compile_options(log_end_power_cut_test PRIVATE -Wall -Wno-int-to-pointer-cast)
target_link_libraries(log_end_power_cut_test PRIVATE m)

enable_testing()
foreach(scenario imu_only with_gnss slow_card)
  add_test(NAME ${scenario} COMMAND log_end_power_cut_test ${scenario})
  set_tests_properties(${scenario} PROPERTIES TIMEOUT 30)
endforeach()

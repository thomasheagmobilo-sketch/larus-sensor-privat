# Host test for e9e9c79: every log file starts with the file header, although
# the communicator (higher priority) may run at any moment while the uSD task
# opens the file. Real uSD_handler.cpp, real flexible_log_file_implementation.cpp
# and the logging block of the real communicator.cpp. Uses the stubs of
# tests/log_end_power_cut and tests/logging_resume. Linux only.
#
#   cmake -S sw_stm32/tests/log_header_first -B build/log_header_first_test
#   cmake --build build/log_header_first_test
#   ctest --test-dir build/log_header_first_test --output-on-failure
#
# -DFIRMWARE_ROOT=<dir> takes the firmware files from another tree (counter-check).
cmake_minimum_required(VERSION 3.16)
project(log_header_first_test CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_EXTENSIONS ON) # gnu++14, as in the firmware build

get_filename_component(default_sw "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(SW_STM32 "${default_sw}" CACHE PATH "sw_stm32 directory (stubs, lib)")
set(FIRMWARE_ROOT "${SW_STM32}" CACHE PATH "tree that holds the firmware sources")
set(LIB "${SW_STM32}/lib")
set(COMM "${FIRMWARE_ROOT}/Communication")
set(inc "${CMAKE_CURRENT_BINARY_DIR}/include")

function(firmware_value file name out)
  file(STRINGS "${FIRMWARE_ROOT}/${file}" line REGEX "^#define[ \t]+${name}[ \t]+[0-9]+")
  if(NOT line MATCHES "${name}[ \t]+([0-9]+)")
    message(FATAL_ERROR "${name} not found in ${file}")
  endif()
  set(${out} "${CMAKE_MATCH_1}" PARENT_SCOPE)
endfunction()
firmware_value(Core/Inc/system_configuration.h U_SD_WRITE_TO_SYNC_FACTOR SYNC_FACTOR)
firmware_value(Communication/uSD_helpers.cpp MEM_BUFSIZE BUFFER_BYTES)

# A preemption point behind a statement: there the communicator may take over
function(preemptible variable statement)
  string(FIND "${${variable}}" "${statement}" at)
  if(at LESS 0)
    message(FATAL_ERROR "not found in the firmware: ${statement}")
  endif()
  string(REPLACE "${statement}" "${statement} host_preempt();" result "${${variable}}")
  set(${variable} "${result}" PARENT_SCOPE)
endfunction()

file(READ "${COMM}/uSD_handler.cpp" source)
string(REGEX REPLACE "__asm volatile[^;]*;" ";" source "${source}")
string(REPLACE "__get_IPSR()" "host_get_IPSR()" source "${source}")
preemptible(source "write_configuration_data_now.set();")
preemptible(source "logging_active = true;")
file(WRITE "${inc}/uSD_handler_host.cpp" "void host_preempt (void);\n${source}")

file(READ "${COMM}/flexible_log_file_implementation.cpp" source)
preemptible(source "file_is_open = true;")
file(WRITE "${inc}/flexible_log_file_implementation.cpp" "void host_preempt (void);\n${source}")

# what the communicator does for the log file in each 10 ms cycle
file(READ "${COMM}/communicator.cpp" source)
string(FIND "${source}" "bool logging = flex_file.is_open ();" begin)
string(FIND "${source}" "} // log file write loop" end)
if(begin LESS 0 OR end LESS 0)
  message(FATAL_ERROR "logging block not found in communicator.cpp")
endif()
math(EXPR length "${end} - ${begin} + 1")
string(SUBSTRING "${source}" ${begin} ${length} source)
string(REPLACE "EEPROM_file_system <LOWEST_UNUSED_EEPROM_ID>" "host_eeprom_copy_t" source "${source}")
file(WRITE "${inc}/log_part.inc" "${source}\n")

foreach(file uSD_handler.cpp flexible_log_file_implementation.cpp communicator.cpp)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${COMM}/${file}")
endforeach()
foreach(file uSD_handler.h uSD_helpers.h fatfs_access.h flexible_log_file_implementation.h)
  configure_file("${COMM}/${file}" "${inc}/${file}" COPYONLY)
endforeach()

add_executable(log_header_first_test log_header_first_test.cpp
  "${inc}/uSD_handler_host.cpp"
  "${inc}/flexible_log_file_implementation.cpp"
  "${LIB}/Persistent_Data/flexible_log_file.cpp"
  "${LIB}/Persistent_Data/CRC16_table.cpp"
  "${LIB}/Output_Formatter/ascii_support.cpp")
target_include_directories(log_header_first_test PRIVATE
  "${SW_STM32}/tests/log_end_power_cut/stubs"
  "${inc}"
  "${SW_STM32}/tests/logging_resume/stubs"
  "${LIB}/tests/stubs" "${LIB}/Generic_Algorithms" "${LIB}/NAV_Algorithms"
  "${LIB}/Output_Formatter" "${LIB}/Persistent_Data" "${LIB}/ARM_math"
  "${SW_STM32}/Core/Inc")
target_compile_definitions(log_header_first_test PRIVATE
  FIRMWARE_SYNC_FACTOR=${SYNC_FACTOR} FIRMWARE_BUFFER_BYTES=${BUFFER_BYTES}
  LIB_CONFIGURATION="${LIB}/tests/stubs/system_configuration.h")
target_compile_options(log_header_first_test PRIVATE -w)
target_link_libraries(log_header_first_test PRIVATE m)

enable_testing()
foreach(scenario first_file after_landing after_pause after_write_error
		 after_overrun after_open_error after_sd_full)
  add_test(NAME ${scenario} COMMAND log_header_first_test ${scenario})
  set_tests_properties(${scenario} PROPERTIES TIMEOUT 30)
endforeach()

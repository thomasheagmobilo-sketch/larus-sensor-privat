# Host test: recovery of the SD card drivers (FATFS/Target/bsp_driver_sd.c and
# sd_diskio.c) after a failed read or write command and after an unfinished
# transfer, and writing from unaligned buffers.
# The transfer functions of the HAL are cut out of the HAL source, card and
# DMA are simulated.
#
#   cmake -S sw_stm32/tests/sd_recovery -B build/sd_recovery_test
#   cmake --build build/sd_recovery_test
#   ctest --test-dir build/sd_recovery_test --output-on-failure
#
# -DFIRMWARE_ROOT=<dir> takes the firmware files from another tree (counter-check).
cmake_minimum_required(VERSION 3.16)
project(sd_recovery_test C CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_EXTENSIONS ON) # gnu++14

get_filename_component(SW_STM32 "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(FIRMWARE_ROOT "${SW_STM32}" CACHE PATH "tree that holds the firmware sources")

# copies, so that their includes find the stubs first
foreach(file bsp_driver_sd.c bsp_driver_sd.h sd_diskio.c sd_diskio.h fatfs_platform.h)
  configure_file("${FIRMWARE_ROOT}/FATFS/Target/${file}" "${CMAKE_CURRENT_BINARY_DIR}/include/${file}" COPYONLY)
endforeach()

# cut the used functions out of the HAL
set(HAL_SOURCE "${SW_STM32}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_sd.c")
file(READ "${HAL_SOURCE}" hal)
string(REPLACE "\r" "" hal "${hal}")
set(part "#include \"stm32f4xx_hal.h\"\n")
foreach(head
    "static uint32_t SD_SendStatus(SD_HandleTypeDef *hsd, uint32_t *pCardStatus)"
    "HAL_SD_CardStateTypeDef HAL_SD_GetCardState(SD_HandleTypeDef *hsd)"
    "static void SD_DMATransmitCplt(DMA_HandleTypeDef *hdma)"
    "static void SD_DMAReceiveCplt(DMA_HandleTypeDef *hdma)"
    "static void SD_DMAError(DMA_HandleTypeDef *hdma)"
    "static void SD_DMATxAbort(DMA_HandleTypeDef *hdma)"
    "static void SD_DMARxAbort(DMA_HandleTypeDef *hdma)"
    "HAL_StatusTypeDef HAL_SD_ReadBlocks_DMA(SD_HandleTypeDef *hsd, uint8_t *pData, uint32_t BlockAdd, uint32_t NumberOfBlocks)"
    "HAL_StatusTypeDef HAL_SD_WriteBlocks_DMA(SD_HandleTypeDef *hsd, uint8_t *pData, uint32_t BlockAdd, uint32_t NumberOfBlocks)"
    "HAL_StatusTypeDef HAL_SD_Abort(SD_HandleTypeDef *hsd)"
    "void HAL_SD_IRQHandler(SD_HandleTypeDef *hsd)")
  string(FIND "${hal}" "\n${head}\n{" begin)
  if(begin LESS 0)
    message(FATAL_ERROR "'${head}' not found in ${HAL_SOURCE}")
  endif()
  string(SUBSTRING "${hal}" ${begin} -1 text)
  string(FIND "${text}" "\n}\n" end)
  math(EXPR end "${end} + 3")
  string(SUBSTRING "${text}" 0 ${end} text)
  string(APPEND part "${text}")
endforeach()
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/include/hal_sd_part.c" "${part}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${HAL_SOURCE}")

add_executable(sd_recovery_test sd_recovery_test.cpp
  "${CMAKE_CURRENT_BINARY_DIR}/include/hal_sd_part.c"
  "${CMAKE_CURRENT_BINARY_DIR}/include/bsp_driver_sd.c"
  "${CMAKE_CURRENT_BINARY_DIR}/include/sd_diskio.c")
target_include_directories(sd_recovery_test PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/stubs"
  "${CMAKE_CURRENT_BINARY_DIR}/include")
# the firmware casts buffer addresses to uint32_t
target_compile_options(sd_recovery_test PRIVATE -Wall -Wno-unused
  $<$<COMPILE_LANGUAGE:C>:-Wno-pointer-to-int-cast -Wno-sign-compare>)
# the fake DMA gets 32 bit addresses
set_target_properties(sd_recovery_test PROPERTIES POSITION_INDEPENDENT_CODE OFF)
target_compile_options(sd_recovery_test PRIVATE -fno-pie)
# count the abort calls
target_link_options(sd_recovery_test PRIVATE -no-pie
  -Wl,--wrap=BSP_SD_AbortUnfinished -Wl,--wrap=HAL_SD_Abort)

enable_testing()
foreach(scenario normal
    cmd_rejected_multi cmd_rejected_single cmd_no_answer block_length_failed
    stream_left_busy other_transfer_active
    read_timeout read_timeout_unaligned write_timeout write_timeout_unaligned
    read_data_error write_data_error
    not_started card_not_ready card_stays_busy later_sector_not_started
    unaligned_write write_rejected_multi write_rejected_single write_rejected_diskio write_rejected_status_lost)
  add_test(NAME ${scenario} COMMAND sd_recovery_test ${scenario})
  set_tests_properties(${scenario} PROPERTIES TIMEOUT 10)
endforeach()

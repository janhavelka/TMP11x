get_filename_component(library_root "${CMAKE_CURRENT_LIST_DIR}/../../../.." ABSOLUTE)
get_filename_component(library_component "${library_root}" NAME)
set(cli_dir "${library_root}/examples/common")
set(TMP11X_CLI_PROFILE "basic" CACHE STRING "Image profile name for the build receipt")
if(TMP11X_CLI_PROFILE MATCHES "^program(-reset)?$")
  set(program_sources "${cli_dir}/ProgramJournal.cpp" "${library_root}/examples/esp32/S3ProgramBoot.cpp"
                      "${library_root}/examples/esp32/S3ProgramStorage.cpp")
endif()
# IDF collects component dependencies before the profile cache is available.
# Keep the storage dependencies private to the application.
idf_component_register(SRCS "main.cpp" "${cli_dir}/Tmp11xCli.cpp"
                            "${cli_dir}/CliObservations.cpp" "${cli_dir}/CliOperations.cpp" "${cli_dir}/CliTrace.cpp"
                            ${program_sources}
  PRIV_INCLUDE_DIRS "${cli_dir}"
  PRIV_REQUIRES ${library_component} esp_driver_i2c esp_driver_usb_serial_jtag
                esp_timer esp_system esp_hw_support esp_app_format esp_rom freertos log
                vfs esp_vfs_console esp_partition spi_flash hal)

option(TMP11X_SECOND_SENSOR "Allow a second TMP117 at address 0x49" OFF)
if(CONFIG_IDF_TARGET_ESP32S3 AND TMP11X_CLI_PROFILE MATCHES "^(address|bench)$")
  set(trace_script "${library_root}/examples/esp32/trace-iram.ld")
  target_link_options(${COMPONENT_LIB} INTERFACE "LINKER:-T,${trace_script}")
  set_property(TARGET ${COMPONENT_LIB} APPEND PROPERTY INTERFACE_LINK_DEPENDS "${trace_script}")
endif()
if(NOT TMP11X_CLI_PROFILE MATCHES "^(basic|two-address|address|bench|retained|dedicated|broadcast|ara|program|program-reset)$")
  message(FATAL_ERROR "Unknown TMP11X_CLI_PROFILE for the observation app")
endif()
if(TMP11X_CLI_PROFILE MATCHES "^(dedicated|broadcast|ara|program|program-reset)$")
  target_compile_definitions(${COMPONENT_LIB} PRIVATE TMP11X_CLI_DEDICATED=1)
  if(program_sources)
    if(NOT CONFIG_IDF_TARGET_ESP32S3 OR NOT CONFIG_ESPTOOLPY_FLASHSIZE_4MB
        OR NOT CONFIG_PARTITION_TABLE_CUSTOM OR NOT CONFIG_PARTITION_TABLE_CUSTOM_FILENAME STREQUAL "../../esp32/program-idf.csv"
        OR NOT CONFIG_USJ_ENABLE_USB_SERIAL_JTAG OR NOT CONFIG_ESP_CONSOLE_UART_DEFAULT
        OR NOT CONFIG_ESP_CONSOLE_SECONDARY_NONE
        OR CONFIG_ESP_MAIN_TASK_STACK_SIZE LESS 16384)
      message(FATAL_ERROR "Use a fresh S3 PROGRAM build directory with sdkconfig.program")
    endif()
    target_compile_definitions(${COMPONENT_LIB} PRIVATE TMP11X_CLI_PROGRAM=1)
    if(TMP11X_CLI_PROFILE STREQUAL "program-reset")
      target_compile_definitions(${COMPONENT_LIB} PRIVATE TMP11X_CLI_PROGRAM_RESET=1)
    endif()
  elseif(TMP11X_CLI_PROFILE STREQUAL "broadcast")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE TMP11X_CLI_BROADCAST=1)
  elseif(TMP11X_CLI_PROFILE STREQUAL "ara")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE TMP11X_CLI_ARA=1)
  endif()
endif()
set(TMP11X_ADDRESS "0x48" CACHE STRING "Primary TMP117 address selected by the ADD0 strap")
set_property(CACHE TMP11X_ADDRESS PROPERTY STRINGS 0x48 0x49 0x4A 0x4B)
if(NOT TMP11X_ADDRESS MATCHES "^0x4[89AB]$")
  message(FATAL_ERROR "TMP11X_ADDRESS must be 0x48, 0x49, 0x4A or 0x4B")
endif()
set(TMP11X_SCL_HZ "100000" CACHE STRING "I2C SCL frequency in Hz; the sensors allow 1000 to 400000")
if(NOT TMP11X_SCL_HZ MATCHES "^[1-9][0-9]*$" OR TMP11X_SCL_HZ LESS 1000 OR TMP11X_SCL_HZ GREATER 400000)
  message(FATAL_ERROR "TMP11X_SCL_HZ must be 1000 through 400000")
endif()
target_compile_definitions(${COMPONENT_LIB} PRIVATE TMP11X_SECOND_SENSOR=$<BOOL:${TMP11X_SECOND_SENSOR}>
                           TMP11X_CLI_PROFILE="${TMP11X_CLI_PROFILE}"
                           TMP11X_ADDRESS=${TMP11X_ADDRESS} TMP11X_SCL_HZ=${TMP11X_SCL_HZ})
include("${CMAKE_CURRENT_LIST_DIR}/../../FirmwareRevision.cmake")

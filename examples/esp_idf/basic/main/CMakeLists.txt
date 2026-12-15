get_filename_component(library_root "${CMAKE_CURRENT_LIST_DIR}/../../../.." ABSOLUTE)
get_filename_component(library_component "${library_root}" NAME)
set(cli_dir "${library_root}/examples/common")
idf_component_register(SRCS "main.cpp" "${cli_dir}/Tmp11xCli.cpp"
                            "${cli_dir}/CliObservations.cpp" "${cli_dir}/CliOperations.cpp" "${cli_dir}/CliTrace.cpp"
  PRIV_INCLUDE_DIRS "${cli_dir}"
  PRIV_REQUIRES ${library_component} esp_driver_i2c esp_driver_usb_serial_jtag
                esp_timer esp_system esp_hw_support esp_app_format esp_rom freertos log
                vfs esp_vfs_console)

option(TMP11X_SECOND_SENSOR "Allow a second TMP117 at address 0x49" OFF)
set(TMP11X_CLI_PROFILE "basic" CACHE STRING "Observation image profile name for the build receipt")
if(NOT TMP11X_CLI_PROFILE MATCHES "^(basic|two-address|address|bench|retained|dedicated|broadcast|ara)$")
  message(FATAL_ERROR "Unknown TMP11X_CLI_PROFILE for the observation app")
endif()
if(TMP11X_CLI_PROFILE MATCHES "^(dedicated|broadcast|ara)$")
  target_compile_definitions(${COMPONENT_LIB} PRIVATE TMP11X_CLI_DEDICATED=1)
  if(TMP11X_CLI_PROFILE STREQUAL "broadcast")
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

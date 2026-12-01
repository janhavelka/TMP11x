get_filename_component(library_root "${CMAKE_CURRENT_LIST_DIR}/../../../.." ABSOLUTE)
get_filename_component(library_component "${library_root}" NAME)
set(cli_dir "${library_root}/examples/common")
idf_component_register(SRCS "main.cpp" "${cli_dir}/Tmp11xCli.cpp"
                            "${cli_dir}/CliObservations.cpp" "${cli_dir}/CliOperations.cpp"
  PRIV_INCLUDE_DIRS "${cli_dir}"
  PRIV_REQUIRES ${library_component} esp_driver_i2c esp_driver_usb_serial_jtag
                esp_timer esp_system esp_hw_support esp_app_format esp_rom freertos log
                vfs esp_vfs_console)

option(TMP11X_SECOND_SENSOR "Allow a second TMP117 at address 0x49" OFF)
target_compile_definitions(${COMPONENT_LIB} PRIVATE TMP11X_SECOND_SENSOR=$<BOOL:${TMP11X_SECOND_SENSOR}>)
include("${CMAKE_CURRENT_LIST_DIR}/../../FirmwareRevision.cmake")

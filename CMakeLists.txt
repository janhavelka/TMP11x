cmake_minimum_required(VERSION 3.16)

set(TMP11X_SOURCES
  src/Acquisition.cpp
  src/AlertResponse.cpp
  src/Apply.cpp
  src/CommandTable.cpp
  src/Config.cpp
  src/Configuration.cpp
  src/DeviceEvidence.cpp
  src/Diagnostics.cpp
  src/GeneralCall.cpp
  src/Identity.cpp
  src/LatestRead.cpp
  src/OperationBudget.cpp
  src/Operations.cpp
  src/PowerOnImage.cpp
  src/Programming.cpp
  src/RegisterTransport.cpp
  src/Reset.cpp
  src/Scratch.cpp
  src/TMP11x.cpp
  src/Temperature.cpp
  src/Timing.cpp
  src/Version.cpp)

if(COMMAND idf_component_register)
  idf_component_register(SRCS ${TMP11X_SOURCES} INCLUDE_DIRS include)
  target_compile_features(${COMPONENT_LIB} PUBLIC cxx_std_17)
  return()
endif()

# The committed header is generated from library.json before publication.
set(version_header "${CMAKE_CURRENT_SOURCE_DIR}/include/TMP11x/Version.h")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${version_header}")
file(STRINGS "${version_header}" version_line REGEX "^constexpr char VERSION\\[\\]")
string(REGEX MATCH "[0-9]+\\.[0-9]+\\.[0-9]+" package_version "${version_line}")
project(TMP11x VERSION "${package_version}" LANGUAGES CXX)
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

add_library(TMP11x STATIC ${TMP11X_SOURCES})
add_library(TMP11x::TMP11x ALIAS TMP11x)
target_include_directories(TMP11x PUBLIC
  "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
  "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>")
target_compile_features(TMP11x PUBLIC cxx_std_17)

set(package_dir "${CMAKE_INSTALL_LIBDIR}/cmake/TMP11x")
write_basic_package_version_file("${CMAKE_CURRENT_BINARY_DIR}/TMP11xConfigVersion.cmake"
  VERSION "${PROJECT_VERSION}" COMPATIBILITY ExactVersion)
install(TARGETS TMP11x EXPORT TMP11xTargets ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}")
install(DIRECTORY include/TMP11x DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}" FILES_MATCHING PATTERN "*.h")
install(FILES LICENSE DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/TMP11x")
install(EXPORT TMP11xTargets FILE TMP11xConfig.cmake NAMESPACE TMP11x:: DESTINATION "${package_dir}")
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/TMP11xConfigVersion.cmake" DESTINATION "${package_dir}")

option(TMP11X_BUILD_TESTS "Build and register TMP11x host tests" OFF)
if(TMP11X_BUILD_TESTS)
  enable_testing()
  find_package(Python3 3.10 REQUIRED COMPONENTS Interpreter)

  # Compile each shipped header as the first and only include, with the
  # same public include path a standalone source consumer receives.
  file(GLOB_RECURSE shipped_headers CONFIGURE_DEPENDS
    RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}/include" "include/TMP11x/*.h")
  add_library(tmp11x_header_checks OBJECT)
  target_link_libraries(tmp11x_header_checks PRIVATE TMP11x)
  set_target_properties(tmp11x_header_checks PROPERTIES UNITY_BUILD OFF)
  foreach(header IN LISTS shipped_headers)
    set(unit "${CMAKE_CURRENT_BINARY_DIR}/header_checks/${header}.cpp")
    file(GENERATE OUTPUT "${unit}" CONTENT "#include <${header}>\n")
    target_sources(tmp11x_header_checks PRIVATE "${unit}")
  endforeach()

  add_executable(tmp11x_version_test test/test_version.cpp)
  target_link_libraries(tmp11x_version_test PRIVATE TMP11x)
  add_test(NAME version_cpp COMMAND tmp11x_version_test)

  add_executable(tmp11x_value_types_test
    test/test_value_types.cpp
    test/config_header.cpp
    test/status_header.cpp)
  target_link_libraries(tmp11x_value_types_test PRIVATE TMP11x)
  target_include_directories(tmp11x_value_types_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  add_test(NAME value_types_cpp COMMAND tmp11x_value_types_test)

  add_executable(tmp11x_register_transport_test
    test/test_command_table.cpp
    test/test_register_transport.cpp
    test/support/FakeTmp11xDevice.cpp)
  target_link_libraries(tmp11x_register_transport_test PRIVATE TMP11x)
  target_include_directories(tmp11x_register_transport_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  add_test(NAME register_transport_cpp COMMAND tmp11x_register_transport_test)

  add_executable(tmp11x_reset_test
    test/test_reset.cpp
    test/support/FakeTmp11xDevice.cpp)
  target_link_libraries(tmp11x_reset_test PRIVATE TMP11x)
  target_include_directories(tmp11x_reset_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  add_test(NAME reset_cpp COMMAND tmp11x_reset_test)

  add_executable(tmp11x_general_call_test test/test_general_call.cpp test/support/FakeTmp11xDevice.cpp)
  target_link_libraries(tmp11x_general_call_test PRIVATE TMP11x)
  add_test(NAME general_call_cpp COMMAND tmp11x_general_call_test)

  add_executable(tmp11x_alert_response_test test/test_alert_response.cpp test/support/FakeTmp11xDevice.cpp)
  target_link_libraries(tmp11x_alert_response_test PRIVATE TMP11x)
  add_test(NAME alert_response_cpp COMMAND tmp11x_alert_response_test)

  add_executable(tmp11x_unverified_reset_test test/test_unverified_reset.cpp test/support/FakeTmp11xDevice.cpp)
  target_link_libraries(tmp11x_unverified_reset_test PRIVATE TMP11x)
  add_test(NAME unverified_reset_cpp COMMAND tmp11x_unverified_reset_test)

  add_executable(tmp11x_reset_outcomes_test
    test/test_reset_outcomes.cpp
    test/support/FakeTmp11xDevice.cpp)
  target_link_libraries(tmp11x_reset_outcomes_test PRIVATE TMP11x)
  add_test(NAME reset_outcomes_cpp COMMAND tmp11x_reset_outcomes_test)

  add_executable(tmp11x_identity_test
    test/test_identity.cpp
    test/support/FakeTmp11xDevice.cpp)
  target_link_libraries(tmp11x_identity_test PRIVATE TMP11x)
  target_include_directories(tmp11x_identity_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  add_test(NAME identity_cpp COMMAND tmp11x_identity_test)

  add_executable(tmp11x_binding_test
    test/test_binding.cpp
    test/support/FakeTmp11xDevice.cpp)
  target_link_libraries(tmp11x_binding_test PRIVATE TMP11x)
  add_test(NAME binding_cpp COMMAND tmp11x_binding_test)

  add_executable(tmp11x_eeprom_test
    test/test_eeprom.cpp
    test/support/FakeTmp11xDevice.cpp)
  target_link_libraries(tmp11x_eeprom_test PRIVATE TMP11x)
  add_test(NAME eeprom_cpp COMMAND tmp11x_eeprom_test)

  add_executable(tmp11x_power_on_image_test test/test_power_on_image.cpp test/support/FakeTmp11xDevice.cpp)
  target_link_libraries(tmp11x_power_on_image_test PRIVATE TMP11x)
  add_test(NAME power_on_image_cpp COMMAND tmp11x_power_on_image_test)

  add_executable(tmp11x_eeprom_fixture_test test/test_eeprom_fixture.cpp test/support/FakeTmp11xDevice.cpp)
  target_link_libraries(tmp11x_eeprom_fixture_test PRIVATE TMP11x)
  add_test(NAME eeprom_fixture_cpp COMMAND tmp11x_eeprom_fixture_test)

  add_executable(tmp11x_scratch_test test/test_scratch.cpp test/support/FakeTmp11xDevice.cpp)
  target_link_libraries(tmp11x_scratch_test PRIVATE TMP11x)
  add_test(NAME scratch_cpp COMMAND tmp11x_scratch_test)

  add_executable(tmp11x_programming_test test/test_programming.cpp test/support/FakeTmp11xDevice.cpp)
  target_link_libraries(tmp11x_programming_test PRIVATE TMP11x)
  target_include_directories(tmp11x_programming_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  add_test(NAME programming_cpp COMMAND tmp11x_programming_test)

  add_executable(tmp11x_diagnostics_test
    test/test_diagnostics.cpp
    test/support/FakeTmp11xDevice.cpp)
  target_link_libraries(tmp11x_diagnostics_test PRIVATE TMP11x)
  target_include_directories(tmp11x_diagnostics_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  add_test(NAME diagnostics_cpp COMMAND tmp11x_diagnostics_test)

  add_executable(tmp11x_health_test
    test/test_health.cpp
    test/support/FakeTmp11xDevice.cpp)
  target_link_libraries(tmp11x_health_test PRIVATE TMP11x)
  target_include_directories(tmp11x_health_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  add_test(NAME health_cpp COMMAND tmp11x_health_test)

  add_executable(tmp11x_temperature_test test/test_temperature.cpp)
  target_link_libraries(tmp11x_temperature_test PRIVATE TMP11x)
  add_test(NAME temperature_cpp COMMAND tmp11x_temperature_test)

  add_executable(tmp11x_configuration_test test/test_configuration.cpp)
  target_link_libraries(tmp11x_configuration_test PRIVATE TMP11x)
  add_test(NAME configuration_cpp COMMAND tmp11x_configuration_test)

  add_executable(tmp11x_timing_test test/test_timing.cpp)
  target_link_libraries(tmp11x_timing_test PRIVATE TMP11x)
  add_test(NAME timing_cpp COMMAND tmp11x_timing_test)

  add_executable(tmp11x_conversion_settings_test
    test/test_conversion_settings.cpp
    test/support/FakeTmp11xDevice.cpp)
  target_link_libraries(tmp11x_conversion_settings_test PRIVATE TMP11x)
  target_include_directories(tmp11x_conversion_settings_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  add_test(NAME conversion_settings_cpp COMMAND tmp11x_conversion_settings_test)

  add_executable(tmp11x_averaging_blocks_test
    test/test_averaging_blocks.cpp
    test/support/FakeTmp11xDevice.cpp)
  target_link_libraries(tmp11x_averaging_blocks_test PRIVATE TMP11x)
  add_test(NAME averaging_blocks_cpp COMMAND tmp11x_averaging_blocks_test)

  add_executable(tmp11x_limits_test
    test/test_limits.cpp
    test/support/FakeTmp11xDevice.cpp)
  target_link_libraries(tmp11x_limits_test PRIVATE TMP11x)
  add_test(NAME limits_cpp COMMAND tmp11x_limits_test)

  add_executable(tmp11x_alert_comparator_test
    test/test_alert_comparator.cpp
    test/support/FakeTmp11xDevice.cpp)
  target_link_libraries(tmp11x_alert_comparator_test PRIVATE TMP11x)
  add_test(NAME alert_comparator_cpp COMMAND tmp11x_alert_comparator_test)

  add_executable(tmp11x_latest_test
    test/test_latest.cpp
    test/support/FakeTmp11xDevice.cpp)
  target_link_libraries(tmp11x_latest_test PRIVATE TMP11x)
  target_include_directories(tmp11x_latest_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  add_test(NAME latest_cpp COMMAND tmp11x_latest_test)

  add_executable(tmp11x_acquisition_test
    test/test_acquisition.cpp
    test/support/FakeTmp11xDevice.cpp)
  target_link_libraries(tmp11x_acquisition_test PRIVATE TMP11x)
  target_include_directories(tmp11x_acquisition_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  add_test(NAME acquisition_cpp COMMAND tmp11x_acquisition_test)

  add_executable(tmp11x_trigger_test test/test_trigger.cpp test/support/FakeTmp11xDevice.cpp)
  target_link_libraries(tmp11x_trigger_test PRIVATE TMP11x)
  add_test(NAME trigger_cpp COMMAND tmp11x_trigger_test)

  add_executable(tmp11x_apply_test
    test/test_apply.cpp
    test/support/FakeTmp11xDevice.cpp)
  target_link_libraries(tmp11x_apply_test PRIVATE TMP11x)
  target_include_directories(tmp11x_apply_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  add_test(NAME apply_cpp COMMAND tmp11x_apply_test)

  add_executable(tmp11x_trust_test
    test/test_trust.cpp
    test/support/FakeTmp11xDevice.cpp)
  target_link_libraries(tmp11x_trust_test PRIVATE TMP11x)
  add_test(NAME trust_cpp COMMAND tmp11x_trust_test)

  add_executable(tmp11x_sync_api_test
    test/test_sync_api.cpp
    test/support/FakeTmp11xDevice.cpp)
  target_link_libraries(tmp11x_sync_api_test PRIVATE TMP11x)
  target_include_directories(tmp11x_sync_api_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/examples/native_consumer")
  add_test(NAME sync_api_cpp COMMAND tmp11x_sync_api_test)

  add_executable(tmp11x_job_lifecycle_test
    test/test_job_lifecycle.cpp
    test/support/FakeTmp11xDevice.cpp)
  target_link_libraries(tmp11x_job_lifecycle_test PRIVATE TMP11x)
  target_include_directories(tmp11x_job_lifecycle_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  add_test(NAME job_lifecycle_cpp COMMAND tmp11x_job_lifecycle_test)

  add_executable(tmp11x_configuration_jobs_test
    test/test_configuration_jobs.cpp
    test/support/FakeTmp11xDevice.cpp)
  target_link_libraries(tmp11x_configuration_jobs_test PRIVATE TMP11x)
  add_test(NAME configuration_jobs_cpp COMMAND tmp11x_configuration_jobs_test)

  add_executable(tmp11x_adoption_test test/test_adoption.cpp test/support/FakeTmp11xDevice.cpp)
  target_link_libraries(tmp11x_adoption_test PRIVATE TMP11x)
  add_test(NAME adoption_cpp COMMAND tmp11x_adoption_test)

  add_executable(tmp11x_measurement_jobs_test
    test/test_measurement_jobs.cpp
    test/support/FakeTmp11xDevice.cpp)
  target_link_libraries(tmp11x_measurement_jobs_test PRIVATE TMP11x)
  add_test(NAME measurement_jobs_cpp COMMAND tmp11x_measurement_jobs_test)

  add_executable(tmp11x_arduino_adapter_test
    test/test_arduino_adapter.cpp
    test/test_arduino_wire.cpp
    test/support/FakeTmp11xDevice.cpp)
  target_link_libraries(tmp11x_arduino_adapter_test PRIVATE TMP11x)
  add_test(NAME arduino_adapter_cpp COMMAND tmp11x_arduino_adapter_test)

  add_executable(tmp11x_idf_adapter_test test/test_idf_adapter.cpp)
  target_link_libraries(tmp11x_idf_adapter_test PRIVATE TMP11x)
  add_test(NAME idf_adapter_cpp COMMAND tmp11x_idf_adapter_test)

  add_executable(tmp11x_shared_bus_test test/test_shared_bus.cpp test/support/FakeTmp11xDevice.cpp)
  target_link_libraries(tmp11x_shared_bus_test PRIVATE TMP11x)
  add_test(NAME shared_bus_cpp COMMAND tmp11x_shared_bus_test)

  foreach(cli tmp11x_cli tmp11x_cli_dedicated tmp11x_cli_program tmp11x_cli_direct_program tmp11x_cli_segment
              tmp11x_cli_broadcast tmp11x_cli_ara tmp11x_cli_program_reset)
    add_library(${cli} STATIC examples/common/Tmp11xCli.cpp examples/common/CliObservations.cpp
                              examples/common/CliOperations.cpp examples/common/CliTrace.cpp)
    target_link_libraries(${cli} PUBLIC TMP11x)
    target_include_directories(${cli} PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/examples/common")
  endforeach()
  target_compile_definitions(tmp11x_cli_dedicated PUBLIC TMP11X_CLI_DEDICATED=1)
  target_compile_definitions(tmp11x_cli_segment PUBLIC TMP11X_CLI_DEDICATED=1 TMP11X_CLI_SEGMENT=1)
  foreach(profile broadcast ara)
    string(TOUPPER "${profile}" flag)
    target_compile_definitions(tmp11x_cli_${profile} PUBLIC TMP11X_CLI_DEDICATED=1 TMP11X_CLI_${flag}=1)
    add_executable(tmp11x_cli_${profile}_test test/cli/direct_segment.cpp test/support/FakeTmp11xDevice.cpp)
    target_link_libraries(tmp11x_cli_${profile}_test PRIVATE tmp11x_cli_${profile})
    target_include_directories(tmp11x_cli_${profile}_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/test")
    add_test(NAME cli_${profile}_cpp COMMAND tmp11x_cli_${profile}_test)
  endforeach()
  add_executable(tmp11x_cli_segment_fixture test/cli/fixture.cpp test/support/FakeTmp11xDevice.cpp)
  add_executable(tmp11x_cli_segment_test test/cli/segment.cpp test/support/FakeTmp11xDevice.cpp)
  foreach(target tmp11x_cli_segment_fixture tmp11x_cli_segment_test)
    target_link_libraries(${target} PRIVATE tmp11x_cli_segment)
    target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/test")
  endforeach()
  add_test(NAME cli_segment_cpp COMMAND tmp11x_cli_segment_test)
  add_test(NAME hil_runner_segment COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/test/test_hil_segment.py" "$<TARGET_FILE:tmp11x_cli_segment_fixture>")
  add_test(NAME cli_segment_golden COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/test/cli/test_segment.py"
    "$<TARGET_FILE:tmp11x_cli_segment_fixture>" "$<TARGET_FILE:tmp11x_cli_program_fixture>"
    "$<TARGET_FILE:tmp11x_cli_dedicated_fixture>" "$<TARGET_FILE:tmp11x_cli_fixture>")
  target_compile_definitions(tmp11x_cli_program PUBLIC TMP11X_CLI_PROGRAM_FIXTURE=1)
  target_sources(tmp11x_cli_direct_program PRIVATE examples/common/ProgramJournal.cpp)
  target_compile_definitions(tmp11x_cli_program_reset PUBLIC TMP11X_CLI_PROGRAM_RESET=1)
  target_sources(tmp11x_cli_program_reset PRIVATE examples/common/ProgramJournal.cpp)
  foreach(profile program direct_program program_reset)
    target_compile_definitions(tmp11x_cli_${profile} PUBLIC TMP11X_CLI_DEDICATED=1 TMP11X_CLI_PROGRAM=1)
    add_executable(tmp11x_cli_${profile}_fixture test/cli/fixture.cpp test/support/FakeTmp11xDevice.cpp)
    add_executable(tmp11x_cli_${profile}_test test/cli/${profile}.cpp test/support/FakeTmp11xDevice.cpp)
    foreach(target tmp11x_cli_${profile}_fixture tmp11x_cli_${profile}_test)
      target_link_libraries(${target} PRIVATE tmp11x_cli_${profile})
      target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/test")
    endforeach()
    add_test(NAME cli_${profile}_cpp COMMAND tmp11x_cli_${profile}_test)
  endforeach()
  target_sources(tmp11x_cli_direct_program_test PRIVATE test/cli/s3_storage.cpp)
  foreach(target tmp11x_cli_direct_program_test tmp11x_cli_program_reset_test)
    target_sources(${target} PRIVATE test/cli/s3_console.cpp test/cli/s3_usb.cpp)
  endforeach()
  foreach(target tmp11x_cli_direct_program_test tmp11x_cli_program_reset_test
                 tmp11x_cli_direct_program_fixture tmp11x_cli_program_reset_fixture)
    target_sources(${target} PRIVATE test/cli/esp/PartitionDouble.cpp examples/esp32/S3ProgramStorage.cpp
                                      examples/esp32/S3ProgramBoot.cpp)
    target_include_directories(${target} PRIVATE examples/esp32 test/cli/esp)
    target_compile_definitions(${target} PRIVATE CONFIG_IDF_TARGET_ESP32S3=1)
  endforeach()
  add_test(NAME cli_program_golden COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/test/cli/test_program.py"
    "$<TARGET_FILE:tmp11x_cli_program_fixture>" "$<TARGET_FILE:tmp11x_cli_dedicated_fixture>"
    "$<TARGET_FILE:tmp11x_cli_fixture>" "$<TARGET_FILE:tmp11x_cli_direct_program_fixture>")
  add_test(NAME cli_program_reset_golden COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/test/cli/test_program_reset.py"
    "$<TARGET_FILE:tmp11x_cli_program_reset_fixture>" "$<TARGET_FILE:tmp11x_cli_direct_program_fixture>"
    "$<TARGET_FILE:tmp11x_cli_program_fixture>" "$<TARGET_FILE:tmp11x_cli_segment_fixture>"
    "$<TARGET_FILE:tmp11x_cli_dedicated_fixture>" "$<TARGET_FILE:tmp11x_cli_fixture>")
  add_executable(tmp11x_cli_dedicated_fixture test/cli/fixture.cpp test/support/FakeTmp11xDevice.cpp)
  add_executable(tmp11x_cli_scratch_test test/cli/scratch.cpp test/support/FakeTmp11xDevice.cpp)
  foreach(target tmp11x_cli_dedicated_fixture tmp11x_cli_scratch_test)
    target_link_libraries(${target} PRIVATE tmp11x_cli_dedicated)
    target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/test")
  endforeach()
  add_test(NAME cli_scratch_cpp COMMAND tmp11x_cli_scratch_test)
  add_test(NAME hil_runner_scratch COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/test/cli/test_scratch.py"
    "$<TARGET_FILE:tmp11x_cli_dedicated_fixture>" "$<TARGET_FILE:tmp11x_cli_fixture>")
  add_executable(tmp11x_cli_fixture test/cli/fixture.cpp test/support/FakeTmp11xDevice.cpp)
  add_executable(tmp11x_cli_parser_test test/cli/parser.cpp test/support/FakeTmp11xDevice.cpp)
  add_executable(tmp11x_cli_operations_test test/cli/operations.cpp test/support/FakeTmp11xDevice.cpp)
  add_executable(tmp11x_cli_trace_test test/cli/trace.cpp test/support/FakeTmp11xDevice.cpp)
  foreach(target tmp11x_cli_fixture tmp11x_cli_parser_test tmp11x_cli_operations_test tmp11x_cli_trace_test)
    target_link_libraries(${target} PRIVATE tmp11x_cli)
    target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/test")
  endforeach()
  add_test(NAME cli_parser_cpp COMMAND tmp11x_cli_parser_test)
  add_test(NAME cli_operations_cpp COMMAND tmp11x_cli_operations_test)
  add_test(NAME cli_trace_cpp COMMAND tmp11x_cli_trace_test)
  add_test(NAME cli_golden COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/test/cli/test_golden.py" "$<TARGET_FILE:tmp11x_cli_fixture>")
  add_test(NAME hil_runner_unit COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/test/test_hil_runner.py")
  add_test(NAME hil_runner_fixture COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/test/test_hil_fixture.py" "$<TARGET_FILE:tmp11x_cli_fixture>")
  add_test(NAME hil_runner_serial COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/test/test_hil_serial.py")
  add_test(NAME hil_runner_serial_segment COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/test/test_hil_serial_segment.py")
  add_test(NAME hil_runner_owner COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/test/test_hil_owner.py" "$<TARGET_FILE:tmp11x_cli_direct_program_fixture>")
  add_test(NAME hil_runner_boot COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/test/test_hil_boot.py" "$<TARGET_FILE:tmp11x_cli_direct_program_fixture>")
  add_test(NAME hil_runner_program_serial COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/test/test_hil_program_serial.py" "$<TARGET_FILE:tmp11x_cli_direct_program_fixture>" SerialBoot)
  add_test(NAME hil_runner_program_dispatch COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/test/test_hil_program_serial.py" "$<TARGET_FILE:tmp11x_cli_direct_program_fixture>" SerialDispatch)
  add_test(NAME hil_runner_program_reload COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/test/test_hil_program_serial.py" "$<TARGET_FILE:tmp11x_cli_direct_program_fixture>" SerialReload)
  add_test(NAME hil_runner_program_restore COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/test/test_hil_program_restore.py" "$<TARGET_FILE:tmp11x_cli_direct_program_fixture>")
  add_test(NAME hil_runner_program_reset COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/test/test_hil_program_reset.py" "$<TARGET_FILE:tmp11x_cli_program_reset_fixture>")
  add_test(NAME hil_runner_program_cli COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/test/test_hil_program_cli.py" "$<TARGET_FILE:tmp11x_cli_direct_program_fixture>")
  add_test(NAME hil_runner_program_reset_cli COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/test/test_hil_program_reset_cli.py" "$<TARGET_FILE:tmp11x_cli_program_reset_fixture>")
  add_test(NAME hil_runner_budget COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/test/test_hil_budget.py")
  add_test(NAME hil_runner_program COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/test/test_hil_program.py" "$<TARGET_FILE:tmp11x_cli_program_fixture>" Program)
  add_test(NAME hil_runner_program_pair COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/test/test_hil_program.py" "$<TARGET_FILE:tmp11x_cli_program_fixture>" ProgramPair)
  add_test(NAME hil_runner_program_restart COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/test/test_hil_program.py" "$<TARGET_FILE:tmp11x_cli_program_fixture>" ProgramRestart)
  if(WIN32)
    # Each PROGRAM poll checks a real ledger on disk. Avoid competing
    # flushes across suites under parallel CTest without relaxing deadlines
    # or serializing the competing owners exercised inside a test.
    set_tests_properties(hil_runner_program hil_runner_program_restart
                         hil_runner_owner hil_runner_boot hil_runner_program_serial hil_runner_program_restore
                         hil_runner_program_dispatch hil_runner_program_reload
                         hil_runner_program_cli hil_runner_program_reset hil_runner_program_reset_cli
                         PROPERTIES RESOURCE_LOCK program_ledger_io)
    # The paired six-model sweep also hits its per-dispatch deadline
    # alongside the non-ledger campaigns. Give it a separate CTest slot.
    set_tests_properties(hil_runner_program_pair PROPERTIES RUN_SERIAL TRUE)
  endif()
  add_test(NAME hil_runner_trial COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/test/test_hil_trial.py" "$<TARGET_FILE:tmp11x_cli_fixture>")
  add_test(NAME hil_runner_campaigns COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/test/test_hil_campaigns.py" "$<TARGET_FILE:tmp11x_cli_fixture>")
  add_test(NAME hil_runner_marker COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/test/test_hil_marker.py" "$<TARGET_FILE:tmp11x_cli_fixture>")
  foreach(model TMP116 TMP116N TMP117 TMP117M TMP117N TMP119)
    add_test(NAME hil_runner_exercise_${model} COMMAND "${Python3_EXECUTABLE}" -B
      "${CMAKE_CURRENT_SOURCE_DIR}/test/test_hil_exercise.py" "$<TARGET_FILE:tmp11x_cli_fixture>" "${model}")
  endforeach()
  add_test(NAME hil_runner_trace_sweep COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/test/test_hil_trace_sweep.py" "$<TARGET_FILE:tmp11x_cli_fixture>")

  foreach(target TMP11x tmp11x_header_checks tmp11x_version_test
                 tmp11x_value_types_test tmp11x_register_transport_test tmp11x_identity_test
                 tmp11x_binding_test tmp11x_health_test tmp11x_temperature_test tmp11x_latest_test
                 tmp11x_configuration_test tmp11x_apply_test tmp11x_trust_test tmp11x_timing_test
                 tmp11x_conversion_settings_test tmp11x_averaging_blocks_test tmp11x_acquisition_test tmp11x_trigger_test
                 tmp11x_limits_test tmp11x_alert_comparator_test tmp11x_eeprom_test tmp11x_power_on_image_test
                 tmp11x_eeprom_fixture_test tmp11x_scratch_test tmp11x_programming_test tmp11x_reset_test
                 tmp11x_reset_outcomes_test tmp11x_unverified_reset_test tmp11x_diagnostics_test tmp11x_general_call_test
                 tmp11x_alert_response_test tmp11x_sync_api_test tmp11x_job_lifecycle_test
                 tmp11x_configuration_jobs_test tmp11x_adoption_test tmp11x_measurement_jobs_test tmp11x_arduino_adapter_test
                 tmp11x_idf_adapter_test tmp11x_shared_bus_test tmp11x_cli
                 tmp11x_cli_dedicated tmp11x_cli_dedicated_fixture tmp11x_cli_scratch_test
                 tmp11x_cli_program tmp11x_cli_program_fixture tmp11x_cli_program_test
                 tmp11x_cli_direct_program tmp11x_cli_direct_program_fixture tmp11x_cli_direct_program_test
                 tmp11x_cli_program_reset tmp11x_cli_program_reset_fixture tmp11x_cli_program_reset_test
                 tmp11x_cli_segment tmp11x_cli_segment_fixture tmp11x_cli_segment_test
                 tmp11x_cli_broadcast tmp11x_cli_broadcast_test tmp11x_cli_ara tmp11x_cli_ara_test
                 tmp11x_cli_fixture tmp11x_cli_parser_test tmp11x_cli_operations_test tmp11x_cli_trace_test)
    set_target_properties(${target} PROPERTIES
      CXX_STANDARD 17 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO)
    if(MSVC)
      target_compile_options(${target} PRIVATE /W4 /WX /permissive-)
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
      target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
  endforeach()

  add_test(NAME version_generator_check
    COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/scripts/generate_version.py" check)
  add_test(NAME version_sync
    COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_version_sync.py")
  add_test(NAME version_generator_regressions
    COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/scripts/test_generate_version.py")
  add_test(NAME register_ledger
    COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_register_ledger.py")
  add_test(NAME register_ledger_regressions
    COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_check_register_ledger.py")
  add_test(NAME doxygen_public
    COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_doxygen.py")
  add_test(NAME doxygen_regressions
    COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_check_doxygen.py")
  add_test(NAME package_regressions
    COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_check_package.py")
  add_test(NAME firmware_image_regressions
    COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_check_firmware_image.py")
  add_test(NAME package_consumers
    COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_package.py"
            --generator "${CMAKE_GENERATOR}")

  get_property(host_tests DIRECTORY PROPERTY TESTS)
  set_tests_properties(${host_tests} PROPERTIES TIMEOUT 120)
  set_tests_properties(package_consumers PROPERTIES TIMEOUT 600)
endif()

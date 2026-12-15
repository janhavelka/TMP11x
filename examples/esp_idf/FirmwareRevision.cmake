# Attach an always-checked source stamp to the app component. Updating the
# header only when its content changes preserves normal incremental builds.
if(NOT CMAKE_SCRIPT_MODE_FILE)
  set(revision_dir "${CMAKE_CURRENT_BINARY_DIR}/generated")
  set(header "${revision_dir}/FirmwareRevision.h")
  add_custom_target(tmp11x_firmware_revision
    COMMAND "${CMAKE_COMMAND}" "-Dlibrary_root=${library_root}" "-Dheader=${header}"
            -P "${CMAKE_CURRENT_LIST_FILE}"
    BYPRODUCTS "${header}"
    VERBATIM)
  add_dependencies(${COMPONENT_LIB} tmp11x_firmware_revision)
  target_include_directories(${COMPONENT_LIB} PRIVATE "${revision_dir}")
  return()
endif()

set(revision "unknown")
if(EXISTS "${library_root}/.git")
  execute_process(COMMAND git --no-optional-locks rev-parse --verify HEAD
    WORKING_DIRECTORY "${library_root}" OUTPUT_VARIABLE head
    OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE head_result)
  execute_process(COMMAND git --no-optional-locks status --porcelain --untracked-files=normal
    -- CMakeLists.txt library.json idf_component.yml include src examples/common examples/esp32 examples/esp_idf examples/shared_bus
    WORKING_DIRECTORY "${library_root}" OUTPUT_VARIABLE changes
    OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE status_result)
  if(head_result STREQUAL "0" AND status_result STREQUAL "0")
    set(revision "${head}")
    if(NOT changes STREQUAL "")
      string(APPEND revision "-dirty")
    endif()
  endif()
endif()
get_filename_component(header_dir "${header}" DIRECTORY)
file(MAKE_DIRECTORY "${header_dir}")
set(content "#pragma once\n#define TMP11X_SOURCE_REVISION \"${revision}\"\n")
if(EXISTS "${header}")
  file(READ "${header}" previous)
endif()
if(NOT previous STREQUAL content)
  file(WRITE "${header}" "${content}")
endif()

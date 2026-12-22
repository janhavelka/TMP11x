cmake_minimum_required(VERSION 3.16)
project(tmp11x_qualified_consumers LANGUAGES CXX)

# The checker copies this project separately. Neither target is shipped.
if(TMP11X_SOURCE_DIR)
  set(TMP11X_BUILD_TESTS OFF)
  add_subdirectory("${TMP11X_SOURCE_DIR}" tmp11x)
else()
  find_package(TMP11x ${TMP11X_EXPECTED_VERSION} EXACT CONFIG REQUIRED)
  get_target_property(deps TMP11x::TMP11x INTERFACE_LINK_LIBRARIES)
  if(deps)
    message(FATAL_ERROR "Unexpected exported dependencies: ${deps}")
  endif()
endif()

add_executable(public_routes public_routes.cpp)
target_link_libraries(public_routes PRIVATE TMP11x::TMP11x)

add_executable(shared_owner shared_owner.cpp)
target_link_libraries(shared_owner PRIVATE TMP11x::TMP11x)
target_include_directories(shared_owner PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../../examples/shared_bus")
target_compile_definitions(shared_owner PRIVATE TMP11X_WITH_TMP1X2=0)

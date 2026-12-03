cmake_minimum_required(VERSION 3.16)
project(tmp11x_native_consumer LANGUAGES CXX)

option(TMP11X_USE_INSTALLED "Use the installed TMP11x package" OFF)
if(TMP11X_USE_INSTALLED)
  find_package(TMP11x CONFIG REQUIRED)
else()
  set(TMP11X_SOURCE_DIR "${CMAKE_CURRENT_LIST_DIR}/../.." CACHE PATH
      "Path to the TMP11x source package")
  set(TMP11X_BUILD_TESTS OFF)
  add_subdirectory("${TMP11X_SOURCE_DIR}" tmp11x)
endif()

add_executable(tmp11x_native_consumer main.cpp read_temperature.h)
target_link_libraries(tmp11x_native_consumer PRIVATE TMP11x::TMP11x)

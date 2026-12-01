get_filename_component(library_root "${CMAKE_CURRENT_LIST_DIR}/../../../.." ABSOLUTE)
get_filename_component(library_component "${library_root}" NAME)
idf_component_register(SRCS "main.cpp" PRIV_REQUIRES ${library_component})
include("${CMAKE_CURRENT_LIST_DIR}/../../FirmwareRevision.cmake")

# Only the explicitly enabled two-library application calls this function.
include(FetchContent)
function(tmp11x_resolve_peer outvar)
  FetchContent_Declare(tmp1x2
    URL "https://codeload.github.com/janhavelka/TMP1x2/tar.gz/0791429f8fce1170e2082f1b011456fc461318b8"
    TLS_VERIFY ON
    SOURCE_DIR "${CMAKE_BINARY_DIR}/_deps/TMP1x2")
  FetchContent_GetProperties(tmp1x2)
  if(NOT tmp1x2_POPULATED)
    FetchContent_Populate(tmp1x2)
  endif()
  set(${outvar} "${tmp1x2_SOURCE_DIR}" PARENT_SCOPE)
endfunction()

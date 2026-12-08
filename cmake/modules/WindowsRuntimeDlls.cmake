# Windows looks for a program's DLLs next to it first. With MariaDB's and
# OpenSSL's copied there, the servers and the tests run straight from the build
# (ctest, gtest's test discovery, a developer's shell) without those folders on
# PATH, and bin/ ships them with the servers.
get_filename_component(_mariadb_dir "${MariaDB_LIBRARY}" DIRECTORY)
file(GLOB _runtime_dlls
  "${_mariadb_dir}/libmariadb.dll"
  "${OPENSSL_INCLUDE_DIR}/../bin/libcrypto-3*.dll")
if(NOT _runtime_dlls)
  message(WARNING "libmariadb.dll and libcrypto-3*.dll not found: put their folders on PATH to run the servers and tests")
endif()
foreach(_dir ${CMAKE_RUNTIME_OUTPUT_DIRECTORY} ${CMAKE_BINARY_DIR}/tests/bin)
  file(COPY ${_runtime_dlls} DESTINATION ${_dir})
endforeach()

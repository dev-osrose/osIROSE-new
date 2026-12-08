
link_directories(${EXTERNAL_BINARY_DIR})

set(PROJECT NodeServer)

project(${PROJECT})


set( SOURCES_MAIN
  src/main.cpp )

set( SOURCES_HEADER
  include/nodeserver.h
  include/nodeclient.h
  include/nodesessions.h
  include/limits/admission.h
  include/limits/bucket.h
  include/limits/flood_watch.h
  include/limits/players.h)

set( SOURCES_BASE
  src/nodeserver.cpp
  src/nodeclient.cpp
  src/nodesessions.cpp
  src/limits/admission.cpp
  src/limits/bucket.cpp
  src/limits/flood_watch.cpp
  src/limits/players.cpp)

set(args
  SQLFILE ${CMAKE_SOURCE_DIR}/schema/sqlite/01-sessions.sql
  SQLROOT ${CMAKE_SOURCE_DIR}/schema
  NAME nodeSessionDB
  OUTPATH ${CMAKE_GEN_SRC_DIR}
)

generate_sql_header(SESSIONS_HEADER ${args})

# Everything but main(), for the tests too.
add_library(node-lib STATIC ${SESSIONS_HEADER} ${SOURCES_BASE} ${SOURCES_HEADER})
target_include_directories(node-lib PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
# Make sure the SQL header is created before the node server is built
add_dependencies(node-lib nodeSessionDB_generated sqlpp23::sqlite3 RoseCommon)
target_link_libraries(node-lib
  PUBLIC
    sqlpp23::sqlite3
    osirose_common::osirose_common
    RoseCommon
)

add_executable(${PROJECT} ${SOURCES_MAIN})
target_link_libraries(${PROJECT} PUBLIC node-lib)
if (GCC)
  # On the executable only: ar takes no linker flags.
  target_link_options(${PROJECT} PRIVATE -Wl,-Map=${PROJECT}.map -Wl,-rpath -Wl,./)
endif()

if (NOT CURL_FOUND)
  add_dependencies(${PROJECT} CURL::libcurl)
endif ()
target_link_libraries(${PROJECT}
    INTERFACE
    CURL::libcurl
    )

add_dependencies(${PROJECT} RoseCommon)
target_link_libraries(${PROJECT}
  PRIVATE
    RoseCommon
)

install(TARGETS ${PROJECT}
        RUNTIME
          DESTINATION bin
          COMPONENT Runtime)

generate_crash_symbols(${PROJECT})

SET_PROPERTY(TARGET ${PROJECT}                PROPERTY FOLDER "Servers")

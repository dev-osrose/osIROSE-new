
link_directories(${EXTERNAL_BINARY_DIR})

set(PROJECT CharServer)
project(${PROJECT})

if (GCC)
  add_compiler_flags(-Wl,-Map=${PROJECT}.map)
  add_linker_flags(-Wl,-rpath -Wl,./)
endif()

set( SOURCES_MAIN
  src/main.cpp
)

set( SOURCES_HEADER
  include/ccharserver.h
  include/ccharclient.h
  include/character_db.h
  include/beginner_spots.h
  include/starting_stats.h
  include/isc_packets.h
  include/ccharisc.h
  include/parties.h
  include/chat_requests.h
  include/chatroom_requests.h
  include/chatrooms.h
  include/clan_mark.h
  include/clan_packets.h
  include/clan_requests.h
  include/clans.h
  include/clans_db.h
  include/friends_db.h
  include/memo_requests.h
  include/memos.h
  include/messenger.h
  include/messenger_requests.h
  include/party_requests.h
  include/user.h
)

set( SOURCES_BASE
  src/ccharserver.cpp
  src/ccharclient.cpp
  src/character_db.cpp
  src/character_rules.cpp
  src/beginner_spots.cpp
  src/starting_stats.cpp
  src/isc_packets.cpp
  src/ccharisc.cpp
  src/parties.cpp
  src/parties_members.cpp
  src/parties_exp.cpp
  src/chat_requests.cpp
  src/chatroom_requests.cpp
  src/chatrooms.cpp
  src/clan_commands.cpp
  src/clan_mark.cpp
  src/clan_marks.cpp
  src/clan_standing.cpp
  src/clan_requests.cpp
  src/clan_packets.cpp
  src/clans.cpp
  src/clans_db.cpp
  src/friends_db.cpp
  src/memo_requests.cpp
  src/memos.cpp
  src/messenger.cpp
  src/messenger_requests.cpp
  src/party_requests.cpp
)

add_executable(${PROJECT} ${SOURCES_MAIN} ${SOURCES_BASE} ${SOURCES_HEADER})

target_include_directories(${PROJECT} PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)

add_dependencies(${PROJECT} RoseCommon)
target_link_libraries(${PROJECT}
  PRIVATE
    RoseCommon
    osirose_common::osirose_common
    ZLIB::ZLIB
)

install(TARGETS ${PROJECT}
        RUNTIME
          DESTINATION bin
          COMPONENT Runtime)

generate_crash_symbols(${PROJECT})

SET_PROPERTY(TARGET ${PROJECT}                PROPERTY FOLDER "Servers")

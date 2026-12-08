# The smoke test's client (docker/smoke/smoke.sh).
add_executable(SmokeBot main.cpp connection.cpp connection.h)
add_dependencies(SmokeBot RoseCommon)
target_link_libraries(SmokeBot PRIVATE RoseCommon osirose_common::osirose_common)
SET_PROPERTY(TARGET SmokeBot PROPERTY FOLDER "Tools")

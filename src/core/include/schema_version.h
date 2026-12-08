#pragma once

#include <sqlpp23/mysql/mysql.h>

#include <cstdint>

namespace Core {

// The schema/updates this build needs. Bump it with each new update file
// (a test checks it is the highest one).
constexpr uint32_t required_schema_version = 16;

// The highest update the database has (0 for one from before the updates).
uint32_t schema_version(sqlpp::mysql::connection& db);

// False, after logging what to do, when the database is behind this build:
// the servers then refuse to start rather than fail on a missing column.
bool schema_is_current(sqlpp::mysql::connection& db);

}  // namespace Core

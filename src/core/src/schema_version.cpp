#include "schema_version.h"

#include "connection.h"
#include "logconsole.h"

namespace Core {

uint32_t schema_version(sqlpp::mysql::connection& db) {
  const osiroseDatabase::SchemaVersion versions{};
  try {
    const auto rows = db(sqlpp::select(sqlpp::max(versions.version).as(sqlpp::alias::a)).from(versions));
    return static_cast<uint32_t>(rows.front().a.value_or(0));
  } catch (const sqlpp::exception&) {
    return 0;  // no schema_version table: a database from before the updates
  }
}

bool schema_is_current(sqlpp::mysql::connection& db) {
  const auto version = schema_version(db);
  if (version >= required_schema_version) return true;
  if (auto log = CLog::GetLogger(log_type::GENERAL).lock()) {
    log->critical("The database is at schema version {}, this server needs {}: run schema/migrate.sh", version,
                  required_schema_version);
  }
  return false;
}

}  // namespace Core

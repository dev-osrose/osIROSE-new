// Copyright 2019 Chirstopher Torres (Raven), L3nn0x
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
// http ://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include "nodesessions.h"
#include "logconsole.h"

Core::ConnectionPool<NodeDB> &connectionPoolMem = Core::ConnectionPool<NodeDB>::getInstance();

void NodeSessions::open_in_memory(bool debug_log) {
  auto db_config = std::make_shared<sqlpp::sqlite3::connection_config>();
  db_config->path_to_database = ":memory:";
  db_config->flags = SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE;
  if (debug_log) {
    db_config->debug = sqlpp::debug_logger{{sqlpp::log_category::all}, [](sqlpp::log_category, const std::string& message) {
                                             if (auto log = Core::CLog::GetLogger(Core::log_type::GENERAL).lock())
                                               log->debug(message);
                                           }};
  }
  connectionPoolMem.addConnector<NodeDB>(
      [db_config]() { return std::make_unique<sqlpp::sqlite3::connection>(db_config); });
  auto conn = connectionPoolMem.getConnection<NodeDB>();
  conn(std::string{R"(CREATE TABLE sessions (
    id int(10) NOT NULL,
    name varchar(64) DEFAULT NULL,
    state int(2) NOT NULL DEFAULT 0,
    charip varchar(20) DEFAULT NULL,
    charport int(20) DEFAULT NULL,
    worldip varchar(20) DEFAULT NULL,
    worldport int(20) DEFAULT NULL,
    PRIMARY KEY (`id`)
  ))"});
}

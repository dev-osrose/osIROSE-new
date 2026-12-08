#pragma once

#include "skills/skillset.h"

#include <sqlpp23/mysql/mysql.h>

// Skills in the database (`skill`): a row per skill with its slot.
namespace Skillset {
std::vector<Stored> load(sqlpp::mysql::connection&, uint32_t character);
void save(sqlpp::mysql::connection&, uint32_t character, const Component::Skills&);
}  // namespace Skillset

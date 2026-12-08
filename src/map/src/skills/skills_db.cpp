#include "skills/skills_db.h"

#include "connection.h"

namespace Skillset {
std::vector<Stored> load(sqlpp::mysql::connection& db, uint32_t character) {
  Core::SkillTable skill{};
  std::vector<Stored> stored;
  for (const auto& row :
       db(sqlpp::select(skill.id, skill.level, skill.slot).from(skill).where(skill.charId == character))) {
    Stored s{static_cast<uint16_t>(row.id), static_cast<uint8_t>(row.level), std::nullopt};
    if (row.slot) s.slot = static_cast<uint16_t>(*row.slot);
    stored.push_back(s);
  }
  return stored;
}

void save(sqlpp::mysql::connection& db, uint32_t character, const Component::Skills& skills) {
  Core::SkillTable skill{};
  db.start_transaction();
  try {
    db(sqlpp::delete_from(skill).where(skill.charId == character));
    for (size_t slot = 0; slot < skills.skills.size(); ++slot) {
      const auto& held = skills.skills[slot];
      if (held.get_id() == 0) continue;
      db(sqlpp::insert_into(skill).set(skill.charId = character, skill.id = held.get_id(),
                                       skill.level = held.get_level(), skill.slot = slot));
    }
    db.commit_transaction();
  } catch (...) {
    db.rollback_transaction();
    throw;
  }
}
}  // namespace Skillset

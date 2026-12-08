#pragma once

#include "json.hpp"

#include <string>

// Reading quest_db.json's fields: a missing one throws (a
// nlohmann::json::exception).
namespace QuestData::Fields {
template <class T>
T number(const nlohmann::json& from, const char* key) {
  return from.at(key).get<T>();
}

inline bool flag(const nlohmann::json& from, const char* key) { return from.at(key).get<int64_t>() != 0; }

// A trigger's name, without the NULs the game's files pad it with.
inline std::string name(const nlohmann::json& from, const char* key) {
  auto text = from.at(key).get<std::string>();
  text.erase(text.find_last_not_of('\0') + 1);
  return text;
}
}  // namespace QuestData::Fields

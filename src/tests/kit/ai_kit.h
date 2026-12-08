#pragma once

#include "components/basic_info.h"
#include "components/battle_stats.h"
#include "components/brain.h"
#include "components/client.h"
#include "components/computed_values.h"
#include "components/level.h"
#include "components/life.h"
#include "components/mob.h"
#include "components/pace.h"
#include "components/position.h"
#include "components/stats.h"
#include "kit/test_kit.h"
#include "systems/ai.h"
#include "teams.h"

#include <algorithm>
#include <string>

// Monsters with AI scripts on a test registry.
namespace AiKit {
using Clock = Systems::Ai::Clock;

// A start time far enough from the clock's epoch.
inline const Clock::time_point t0{std::chrono::hours(1)};

// A roll that always comes up `value` (at most the roll's n): fixed(1) is the
// lowest, a big one the highest.
inline Battle::Roll fixed(int32_t value) {
  return [value](int32_t n) { return std::min(value, n); };
}

// A registry whose data has `rows` (ai_db.json rows) as its AI scripts and
// `walk` as where monsters may walk.
inline Registry registry(const std::string& rows, WalkData walk = {}) {
  auto data = std::make_shared<GameData>();
  data->ai = Ai::scripts_from_json(nlohmann::json::parse(rows));
  data->walk = std::move(walk);
  return TestKit::registry(std::move(data));
}

// Script 1 with `patterns` (a JSON list of {"On", "Rules"}), idle interval 2 s
// and damage rate 50.
inline std::string script(const std::string& patterns) {
  return R"([{"Id": 1, "IdleInterval": 2, "DamageRate": 50, "Patterns": )" + patterns + "}]";
}

// One pattern for `event` with one rule.
inline std::string pattern(const std::string& event, const std::string& conditions, const std::string& actions) {
  return R"([{"On": ")" + event + R"(", "Rules": [{"Conditions": )" + conditions + R"(, "Actions": )" + actions +
         "}]}]";
}

inline constexpr uint16_t walk_speed = 100;
inline constexpr uint16_t run_speed = 400;

inline const std::string set_var0 = R"([{"Type": "SetAIVariable", "Variable": 0, "Value": 1, "Operator": "Set"}])";

// A monster with object id `id` at (x, y) on map 1 (cm), its home there, without a
// Brain yet.
inline Entity monster(Registry& registry, uint16_t id, float x, float y, uint16_t level = 10, int32_t hp = 100) {
  const auto entity = registry.create();
  Component::BasicInfo info{};
  info.id = id;
  info.teamId = Teams::monster;
  registry.emplace<Component::BasicInfo>(entity, info);
  registry.emplace<Component::Mob>(entity, uint16_t{1}, uint16_t{0});
  registry.emplace<Component::Position>(entity, x, y, uint16_t{0}, uint16_t{0}, uint16_t{1});
  registry.emplace<Component::Home>(entity, x, y);
  registry.emplace<Component::Life>(entity, hp, hp);
  registry.emplace<Component::Level>(entity, level, uint64_t{0}, uint64_t{0});
  registry.emplace<Component::BattleStats>(entity);
  registry.emplace<Component::ComputedValues>(entity);
  registry.emplace<Component::Pace>(entity, walk_speed, run_speed);
  return entity;
}

// A monster awake with script 1: its Created pattern has run.
inline Entity awake(Registry& registry, uint16_t id, float x, float y, uint16_t level = 10, int32_t hp = 100) {
  const auto entity = monster(registry, id, x, y, level, hp);
  Systems::Ai::awaken(registry, entity, 1, t0, fixed(1));
  return entity;
}

// A player at (x, y) on map 1.
inline Entity player(Registry& registry, uint16_t id, float x, float y, uint16_t level = 10) {
  const auto entity = TestKit::player(registry, id);
  registry.get<Component::BasicInfo>(entity).teamId = Teams::player;
  registry.emplace<Component::Client>(entity);
  registry.emplace<Component::Position>(entity, x, y, uint16_t{0}, uint16_t{1}, uint16_t{1});
  registry.emplace<Component::Life>(entity, 100, 100);
  registry.emplace<Component::Level>(entity, level, uint64_t{0}, uint64_t{0});
  registry.emplace<Component::BattleStats>(entity);
  registry.emplace<Component::Stats>(entity);
  return entity;
}

inline int32_t var0(const Registry& registry, Entity monster) {
  return registry.get<Component::Brain>(monster).vars[0];
}

}  // namespace AiKit

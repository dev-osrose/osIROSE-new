#include "entity_system.h"

#include "call.h"
#include "combat/battle_stats.h"
#include "components/life.h"
#include "outbox.h"
#include "quests/abilities.h"
#include "srv_quest_data_reply.h"
#include "srv_quest_reward_set_value.h"

#include <algorithm>
#include <array>

// /set: one ability, the GM's own or a player's. The client is told as a
// quest reward's set tells it.
namespace Gm {
namespace {
using Value = RoseCommon::Packet::SrvQuestRewardSetValue;
using Reply = RoseCommon::Packet::SrvQuestDataReply;

struct Ability {
  std::string_view name;
  Value::QuestRewardValueType type;
};

constexpr std::array<Ability, 13> settable{{{"str", Value::STR},
                                            {"dex", Value::DEX},
                                            {"int", Value::INT},
                                            {"con", Value::CON},
                                            {"cha", Value::CHA},
                                            {"sen", Value::SEN},
                                            {"job", Value::CLASS},
                                            {"statpoints", Value::STATPOINT},
                                            {"skillpoints", Value::SKILLPOINT},
                                            {"hp", Value::HP},
                                            {"mp", Value::MP},
                                            {"stamina", Value::STAMINA},
                                            {"union", Value::UNION}}};
}  // namespace

std::string set(Call& call) {
  if (const auto why = arguments(call, 2, 3)) return *why;
  std::string what = call.args[0];
  std::transform(what.begin(), what.end(), what.begin(), [](unsigned char c) { return std::tolower(c); });
  if (what == "level" || what == "exp") {
    return "Levels and experience go through /level and /exp, which hand out each level's points";
  }
  const auto ability = std::find_if(settable.begin(), settable.end(), [&what](const auto& a) { return a.name == what; });
  if (ability == settable.end()) {
    std::string names;
    for (const auto& a : settable) names += (names.empty() ? "" : " ") + std::string(a.name);
    return wrong(call, "Unknown ability '" + call.args[0] + "'; abilities: " + names);
  }
  const auto value = number<int64_t>(call.args[1]);
  if (!value) return invalid(call, call.args[1], "value", "a whole number");
  const auto target = player(call, call.args.size() > 2 ? &call.args[2] : nullptr, "/set");
  if (!target) return target.error;
  auto& registry = call.es.registry();
  if (ability->type == Value::HP && registry.get<Component::Life>(target.entity).hp <= 0) {
    return target.name + " is dead: setting HP raises nobody";
  }
  QuestAbilities::set(registry, target.entity, ability->type, *value);
  const auto now = QuestAbilities::get(registry, target.entity, ability->type);
  // A quest reward's set waits in the client until a trigger's success
  // reply; one naming no trigger before and after applies it at once.
  auto& outbox = registry.ctx<Outbox>();
  outbox.send(Outbox::To::Entity, target.entity, Reply::create(Reply::TRIGGER_SUCCESS, 0, 0));
  outbox.send(Outbox::To::Entity, target.entity, Value::create(ability->type, static_cast<int32_t>(now)));
  outbox.send(Outbox::To::Entity, target.entity, Reply::create(Reply::TRIGGER_SUCCESS, 0, 0));
  Battle::refresh(registry, target.entity);
  return target.name + ": " + what + " " + std::to_string(now);
}

}  // namespace Gm

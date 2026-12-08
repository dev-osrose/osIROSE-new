#include "skills/learning.h"

#include "components/basic_info.h"
#include "entity_system.h"
#include "hotbar.h"
#include "outbox.h"
#include "combat/battle_stats.h"
#include "combat/speed.h"
#include "game_data.h"
#include "skills/passives.h"

#include "srv_skill_level_reply.h"

#include <algorithm>
#include <limits>

using namespace RoseCommon::Packet;

namespace Skillset {
namespace {
// Skill points as the client is told them.
int16_t shown_points(const Registry& registry, Entity entity) {
  return static_cast<int16_t>(
      std::min<uint32_t>(registry.get<Component::BasicInfo>(entity).skillPoints, std::numeric_limits<int16_t>::max()));
}

LearnResult learn_result(LearnError why) {
  switch (why) {
    case LearnError::Known: return SrvSkillLearn::FAILED;
    case LearnError::NeedJob: return SrvSkillLearn::NEED_JOB;
    case LearnError::NeedSkill: return SrvSkillLearn::NEED_SKILL;
    case LearnError::NeedAbility: return SrvSkillLearn::NEED_STAT;
    case LearnError::NoSlot: return SrvSkillLearn::NO_SLOTS;
    case LearnError::Invalid: return SrvSkillLearn::INVALID_SKILL;
    case LearnError::NoPoints: return SrvSkillLearn::NO_POINTS;
  }
  return SrvSkillLearn::FAILED;
}

SrvSkillLevelReply::SkillLevelResult level_result(LevelError why) {
  switch (why) {
    case LevelError::Failed: return SrvSkillLevelReply::FAILED;
    case LevelError::NoPoints: return SrvSkillLevelReply::NO_POINTS;
    case LevelError::NeedAbility: return SrvSkillLevelReply::NEED_STAT;
    case LevelError::NeedJob: return SrvSkillLevelReply::NEED_JOB;
    case LevelError::NeedSkill: return SrvSkillLevelReply::NEED_SKILL;
  }
  return SrvSkillLevelReply::FAILED;
}
}  // namespace

void level_request(EntitySystem& es, Entity entity, const CliSkillLevelReq& packet) {
  auto& registry = es.registry();
  const uint16_t slot = packet.get_slot();
  const auto next = static_cast<uint16_t>(std::max<int16_t>(packet.get_next_index(), 0));
  const auto raised = level_up(registry, entity, slot, next);
  const auto& skills = registry.get<Component::Skills>(entity).skills;
  const auto id = slot < skills.size() ? static_cast<int16_t>(skills[slot].get_id()) : int16_t{0};
  registry.ctx<Outbox>().send(
      Outbox::To::Entity, entity,
      SrvSkillLevelReply::create(raised ? SrvSkillLevelReply::SUCCEEDED : level_result(raised.error()),
                                 packet.get_slot(), id, shown_points(registry, entity)));
  if (raised) changed(registry, entity);
}

bool read_book(Registry& registry, Entity entity, uint16_t id) {
  const auto learned = learn(registry, entity, id);
  tell(registry, entity, learned ? SrvSkillLearn::SUCCEEDED : learn_result(learned.error()), learned.value_or(0), id);
  if (learned) changed(registry, entity);
  return learned.has_value();
}

void tell(Registry& registry, Entity entity, LearnResult result, uint16_t slot, uint16_t id) {
  registry.ctx<Outbox>().send(Outbox::To::Entity, entity,
                              SrvSkillLearn::create(result, static_cast<uint8_t>(slot), static_cast<int16_t>(id),
                                                    shown_points(registry, entity)));
}

void forgot(Registry& registry, Entity entity, const Forgotten& skill) {
  tell(registry, entity, SrvSkillLearn::DELETE, skill.slot, skill.id);
  Hotbars::skill_slots_freed(registry, entity, {skill.slot});
}

void changed(Registry& registry, Entity entity) {
  auto passives = Passive::of(registry.get<Component::Skills>(entity), *registry.ctx<std::shared_ptr<const GameData>>());
  if (const auto* held = registry.try_get<Component::Passives>(entity); held && *held == passives) return;
  registry.emplace_or_replace<Component::Passives>(entity, std::move(passives));
  Battle::refresh(registry, entity);
  Battle::show_speeds(registry, entity);
}
}  // namespace Skillset

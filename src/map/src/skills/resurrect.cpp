#include "skills/resurrect.h"

#include "components/basic_info.h"
#include "components/death_penalty.h"
#include "components/destination.h"
#include "components/level.h"
#include "components/life.h"
#include "components/stamina.h"
#include "components/states.h"
#include "components/target.h"
#include "outbox.h"
#include "skills/effects.h"
#include "skills/skill_hit.h"

#include "srv_clear_status.h"
#include "srv_set_exp.h"
#include "srv_skill_effect.h"

#include <algorithm>
#include <utility>

namespace Resurrect {
namespace {
constexpr uint8_t effect_bit = 1;

// Cancel_PenalEXP: `percent` % of what the last death took, once.
void penalty_back(Registry& registry, Entity target, int32_t percent) {
  const auto taken = std::exchange(registry.get_or_emplace<Component::DeathPenalty>(target).taken, uint64_t{0});
  auto& level = registry.get<Component::Level>(target);
  if (level.level < penalty_back_from) return;
  level.xp += static_cast<uint64_t>(static_cast<float>(taken) * static_cast<float>(std::max(percent, 0)) / 100.f);
  const auto* stamina = registry.try_get<Component::Stamina>(target);
  auto told = RoseCommon::Packet::SrvSetExp::create(static_cast<int64_t>(level.xp),
                                                    static_cast<int16_t>(stamina ? stamina->stamina : 0));
  registry.ctx<Outbox>().send(Outbox::To::Entity, target, std::move(told));
}
}  // namespace

void raise(Registry& registry, Entity caster, Entity target, uint16_t skill, const GameData::Skill& row) {
  auto& outbox = registry.ctx<Outbox>();
  const auto target_id = registry.get<Component::BasicInfo>(target).id;
  outbox.send(Outbox::To::Nearby, target,
              RoseCommon::Packet::SrvSkillEffect::create(target_id, registry.get<Component::BasicInfo>(caster).id,
                                                         skill, SkillHit::shown_int(registry, caster), effect_bit));
  auto& life = registry.get<Component::Life>(target);
  life.hp = hp_percent * life.maxHp / 100;
  registry.remove<Component::Target, Component::Destination>(target);
  penalty_back(registry, target, row.power);
  auto* states = registry.try_get<Component::States>(target);
  const auto cleared = states ? Effects::flags(*states) : 0;
  registry.remove<Component::States>(target);
  if (cleared == 0) return;
  outbox.send(Outbox::To::Nearby, target, RoseCommon::Packet::SrvClearStatus::create(target_id, 0));
}
}  // namespace Resurrect

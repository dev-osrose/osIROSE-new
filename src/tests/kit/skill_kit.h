#pragma once

// Skills for tests: rows, states and the data with them, and a player who
// knows them.

#include "combat/battle_stats.h"
#include "components/basic_info.h"
#include "components/life.h"
#include "components/magic.h"
#include "components/skills.h"
#include "kit/test_kit.h"
#include "outbox.h"
#include "skills/effects.h"
#include "skills/skillset.h"

#include <stdexcept>

namespace SkillKit {
// States: 70 a slow (bad), 71 defence down (bad), 72 attack up (good), 73
// silence (bad), 74 clear all.
constexpr uint16_t slow = 70, defence_down = 71, attack_up = 72, silence = 73, clear_all = 74;

inline SkillRow row(uint16_t kind) {
  SkillRow r;
  r.kind = kind;
  r.level = 1;
  r.page = 1;
  return r;
}

inline std::shared_ptr<GameData> data() {
  auto d = std::make_shared<GameData>();
  const auto status = [&](uint16_t id, uint16_t type, uint8_t kind, bool stacks) {
    auto& s = d->statuses[id];
    s.type = type;
    s.kind = kind;
    s.can_duplicate = stacks;
  };
  status(slow, Effects::Kind::DEC_MOVE_SPEED, 1, true);
  status(defence_down, Effects::Kind::DEC_DEFENCE, 1, true);
  status(attack_up, Effects::Kind::INC_ATTACK, 0, true);
  status(silence, Effects::Kind::DUMB, 1, false);
  status(clear_all, Effects::Kind::CLEAR_ALL, 0, true);
  return d;
}

// A player in a world of `data`, with its limits worked out, full MP and
// its outbox empty.
struct Caster {
  explicit Caster(std::shared_ptr<GameData> d) : es(TestKit::entity_system(std::move(d))) {
    Battle::refresh(registry, me);
    auto& magic = registry.get<Component::Magic>(me);
    magic.mp = magic.maxMp;
    registry.ctx<Outbox>().messages.clear();
  }
  std::unique_ptr<EntitySystem> es;
  Registry& registry = es->registry();
  Entity me = TestKit::character(*es, 1);
  uint16_t id = registry.get<Component::BasicInfo>(me).id;

  int32_t& hp() { return registry.get<Component::Life>(me).hp; }
  int32_t& mp() { return registry.get<Component::Magic>(me).mp; }
  int32_t intelligence() const { return Battle::ability(registry, me, Battle::At::INT).value_or(0); }
  // Its slot of `skill`, learnt now if it is not known.
  uint16_t learn(uint16_t skill) {
    if (const auto slot = Skillset::grant(registry, me, skill)) return *slot;
    const auto& known = registry.get<Component::Skills>(me).skills;
    for (uint16_t slot = 0; slot < known.size(); ++slot) {
      if (known[slot].get_id() == skill) return slot;
    }
    throw std::logic_error("skill not learnt");
  }
  const Component::States& states() { return registry.get_or_emplace<Component::States>(me); }

  // What went out, in order, and to whom.
  template <typename P>
  std::vector<std::pair<const P*, Outbox::To>> sent() {
    std::vector<std::pair<const P*, Outbox::To>> found;
    for (const auto& m : registry.ctx<Outbox>().messages) {
      if (const auto* p = dynamic_cast<const P*>(m.packet.get())) found.emplace_back(p, m.to);
    }
    return found;
  }
  // The packet types that went out, in order.
  std::vector<RoseCommon::ePacketType> types() {
    std::vector<RoseCommon::ePacketType> found;
    for (const auto& m : registry.ctx<Outbox>().messages) found.push_back(m.packet->get_type());
    return found;
  }
};
}  // namespace SkillKit

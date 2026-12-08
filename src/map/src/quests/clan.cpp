#include "quests/clan.h"

#include "components/basic_info.h"
#include "components/guild.h"
#include "components/position.h"
#include "entity_system.h"
#include "game_data.h"
#include "isc_clan_adjust.h"
#include "outbox.h"
#include "quests/vars.h"
#include "skills/skill_row.h"

#include <chrono>
#include <cmath>
#include <optional>

namespace QuestClan {
namespace {
using RoseCommon::Packet::IscClanAdjust;

constexpr uint8_t master = 6;
// A clan skill's skill points are how long it lasts, in 10-minute units.
constexpr uint32_t seconds_per_unit = 600;

int64_t field(const nlohmann::json& fields, const char* key) { return fields.value(key, int64_t{0}); }

uint32_t now() {
  const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(
                           std::chrono::system_clock::now().time_since_epoch()).count();
  return static_cast<uint32_t>(std::clamp<int64_t>(seconds, 0, UINT32_MAX));
}

// A reward's op (5 set, 6 add, 7 take away) as an adjustment's.
std::optional<IscClanAdjust::ClanOp> op(int64_t n) {
  switch (n) {
    case 5: return IscClanAdjust::SET;
    case 6: return IscClanAdjust::ADD;
    case 7: return IscClanAdjust::SUB;
    default: return std::nullopt;
  }
}

void ask(EntitySystem& es, Entity entity, IscClanAdjust packet) {
  es.registry().ctx<Outbox>().send(Outbox::To::CharServer, entity, std::move(packet));
}

bool changed(EntitySystem& es, Entity entity, IscClanAdjust::ClanChange change, int64_t op_field, int64_t value) {
  const auto o = op(op_field);
  if (!o) return false;
  auto packet = IscClanAdjust::create(change);
  packet.set_op(*o).set_value(value);
  ask(es, entity, std::move(packet));
  return true;
}

// The players of `entity`'s clan on its map within `range` of it, it too.
void warp(EntitySystem& es, Entity entity, float range, uint16_t map, float x, float y) {
  auto& registry = es.registry();
  const auto clan = registry.get<Component::Guild>(entity).id;
  const auto here = registry.get<Component::Position>(entity);
  std::vector<Entity> going;
  for (const auto [e, guild, pos] : registry.view<Component::Guild, Component::Position>().each()) {
    if (guild.id == clan && pos.map == here.map && std::hypot(pos.x - here.x, pos.y - here.y) <= range) going.push_back(e);
  }
  for (const auto e : going) es.teleport_entity(e, x, y, map);
}
}  // namespace

bool condition(const Registry& registry, Entity entity, uint32_t kind, const nlohmann::json& f) {
  const auto& guild = registry.get<Component::Guild>(entity);
  if (kind == 23) return (field(f, "Registered") != 0) == (guild.id != 0);
  if (guild.id == 0) return false;
  const auto op = static_cast<uint8_t>(field(f, "Op"));
  switch (kind) {
    case 24: return QuestVars::compare(op, guild.rank, field(f, "Position"));
    case 25: return QuestVars::compare(op, guild.contribution, field(f, "Contribution"));
    case 26: return QuestVars::compare(op, guild.level, field(f, "Grade"));
    case 27: return QuestVars::compare(op, guild.score, field(f, "Points"));
    case 28: return QuestVars::compare(op, guild.money, field(f, "Money"));
    case 29: return QuestVars::compare(op, guild.members, field(f, "MemberCount"));
    case 30: {  // a skill in a range held (op 1) or none (op 0)
      const auto a = field(f, "Skill1"), b = field(f, "Skill2");
      const auto low = std::min(a, b), high = std::max(a, b);
      const auto at = now();
      const bool held = std::ranges::any_of(guild.skills, [&](const Component::GuildSkill& s) {
        return s.id >= low && s.id <= high && (s.expires == 0 || s.expires > at);
      });
      return held == (op == 1);
    }
    default: return false;
  }
}

bool reward(EntitySystem& es, Entity entity, uint32_t kind, const nlohmann::json& f) {
  const auto& guild = es.registry().get<Component::Guild>(entity);
  if (guild.id == 0) return false;
  switch (kind) {
    case 23: ask(es, entity, IscClanAdjust::create(IscClanAdjust::LEVEL)); return true;
    case 24:  // the master's only, as the original
      return guild.rank == master && changed(es, entity, IscClanAdjust::MONEY, field(f, "Op"), field(f, "Money"));
    case 25: return changed(es, entity, IscClanAdjust::SCORE, field(f, "Op"), field(f, "Points"));
    case 27:  // the member's own contribution (the original changed the score)
      return changed(es, entity, IscClanAdjust::CONTRIBUTION, field(f, "Op"), field(f, "Contribution"));
    case 26: {
      const auto skill = static_cast<int16_t>(field(f, "Skill"));
      const bool add = field(f, "Op") == 1;
      auto packet = IscClanAdjust::create(add ? IscClanAdjust::SKILL_ADD : IscClanAdjust::SKILL_REMOVE);
      const auto* row = es.registry().ctx<std::shared_ptr<const GameData>>()->skill(static_cast<uint16_t>(skill));
      const auto units = row ? row->points : 0;
      packet.set_skill(skill).set_expires(add && units > 0 ? now() + units * seconds_per_unit : 0);
      ask(es, entity, std::move(packet));
      return true;
    }
    case 28:
      warp(es, entity, static_cast<float>(field(f, "Range")), static_cast<uint16_t>(field(f, "Zone")),
           static_cast<float>(field(f, "X")), static_cast<float>(field(f, "Y")));
      return true;
    default: return false;
  }
}

void score(EntitySystem& es, Entity entity, int64_t value, bool set) {
  auto packet = IscClanAdjust::create(IscClanAdjust::SCORE);
  packet.set_op(set ? IscClanAdjust::SET : value < 0 ? IscClanAdjust::SUB : IscClanAdjust::ADD);
  packet.set_value(set ? value : std::abs(value));
  ask(es, entity, std::move(packet));
}
}  // namespace QuestClan

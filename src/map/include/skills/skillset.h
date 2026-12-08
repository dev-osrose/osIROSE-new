#pragma once

#include "components/skills.h"
#include "entity.h"

#include <cstdint>
#include <expected>
#include <optional>
#include <vector>

struct GameData;

// A character's skills: where they sit in the skill window (Component::Skills,
// by slot), and what it takes to learn one or level it up
// (CUserDATA::Skill_LearnCondition, Skill_LevelUpCondition). Skill points are
// BasicInfo's.
namespace Skillset {
constexpr uint16_t page_size = 30;  // slots of a skill window page
constexpr uint16_t pages = 4;       // MAX_LEARNED_SKILL_CNT is 120

// RESULT_SKILL_LEARN_*.
enum class LearnError { Known, NeedJob, NeedSkill, NeedAbility, NoSlot, Invalid, NoPoints };
// RESULT_SKILL_LEVELUP_*.
enum class LevelError { Failed, NoPoints, NeedAbility, NeedJob, NeedSkill };

// A skill as kept: its row, level, and slot (none for one kept before slots
// were).
struct Stored {
  uint16_t id = 0;
  uint8_t level = 0;
  std::optional<uint16_t> slot;
};

// A skill no longer known: the row it was at, and its slot.
struct Forgotten {
  uint16_t id = 0;
  uint16_t slot = 0;
};

// The skills by slot: those without one (or with a taken or bad one) get the
// first free slot of their page, in list order.
Component::Skills place(const std::vector<Stored>& stored, const GameData& data);
// The first free slot of `page`.
std::optional<uint16_t> free_slot(const Component::Skills& skills, uint16_t page);
// The row of the skill at level 1 that row `id` is a level of.
uint16_t family(const GameData& data, uint16_t id);

// Learns row `id` (a skill book), checking everything and spending the
// points; its slot.
std::expected<uint16_t, LearnError> learn(Registry&, Entity, uint16_t id);
// Learns row `id` without any check or cost (a reward, a GM); nothing if
// there is no such row or no room. A known skill of the same family becomes
// this row in its slot.
std::optional<uint16_t> grant(Registry&, Entity, uint16_t id);
// Forgets the skill of row `id`'s family, whatever its level.
std::optional<Forgotten> forget(Registry&, Entity, uint16_t id);
// Reward 30 (Reward_InitSKILL, the Taiwan branch): every skill past the
// first page is forgotten, and what each of its levels cost comes back.
std::vector<Forgotten> reset(Registry&, Entity);
// Raises the skill in `slot` to row `next`, its next level, spending the
// points.
std::expected<void, LevelError> level_up(Registry&, Entity, uint16_t slot, uint16_t next);
}  // namespace Skillset

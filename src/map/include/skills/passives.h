#pragma once

#include "components/passives.h"
#include "components/skills.h"
#include "entity.h"

#include <optional>

struct GameData;

// What passive skills (type 15) add to a character (CUserDATA::Skill_LEARN,
// InitPassiveSkill, GetPassiveSkillValue/Rate). Each passive changes up to
// two abilities by a value and a rate. A basic stat (STR to SENSE) takes the
// first change of a passive only, and the last passive in slot order to
// change it counts (the client assigns rather than adds); the passive
// abilities (AT_PSV_*) add up. Used as x + value + x * rate / 100.
namespace Passive {
// The passive abilities (AT_PSV_*).
namespace At {
constexpr uint16_t ATTACK_BARE_HANDS = 41;
constexpr uint16_t ATTACK_ONE_HAND = 42;
constexpr uint16_t ATTACK_TWO_HAND = 43;
constexpr uint16_t ATTACK_BOW = 44;
constexpr uint16_t ATTACK_GUN = 45;
constexpr uint16_t ATTACK_STAFF_WAND = 46;
constexpr uint16_t ATTACK_CROSSBOW = 47;
constexpr uint16_t ATTACK_KATAR_PAIR = 48;
constexpr uint16_t SPEED_BOW = 49;
constexpr uint16_t SPEED_GUN = 50;
constexpr uint16_t SPEED_PAIR = 51;
constexpr uint16_t MOVE_SPEED = 52;
constexpr uint16_t DEFENCE = 53;
constexpr uint16_t MAX_HP = 54;
constexpr uint16_t MAX_MP = 55;
constexpr uint16_t RECOVER_HP = 56;
constexpr uint16_t RECOVER_MP = 57;
constexpr uint16_t WEIGHT = 58;
constexpr uint16_t SAVE_MP = 61;
constexpr uint16_t SUMMONS = 62;
constexpr uint16_t RESISTANCE = 98;
constexpr uint16_t HIT = 99;
constexpr uint16_t CRITICAL = 100;
constexpr uint16_t AVOID = 101;

// The attack passive for a right-hand weapon subtype
// (GetPassiveSkillAttackPower); none without a weapon.
std::optional<uint16_t> attack_for(std::optional<uint16_t> weapon);
// The attack speed passive for a weapon subtype.
std::optional<uint16_t> speed_for(uint16_t weapon);
}  // namespace At

Component::Passives of(const Component::Skills& skills, const GameData& data);

// What `at`'s passives add to `x`; nothing for an entity without passives.
int32_t bonus(const Registry&, Entity, uint16_t at, int32_t x);
// `x` with `at`'s passives.
int32_t raise(const Registry&, Entity, uint16_t at, int32_t x);
// What `at`'s passives add to `x`, unrounded (Cal_RunSPEED's move speed).
float bonus_exact(const Registry&, Entity, uint16_t at, float x);
}  // namespace Passive

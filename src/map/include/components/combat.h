#pragma once
#include <array>
#include <cstdint>
#include <vector>

namespace Component {

  // This is not a component! Just the data!
  struct tDamage {
    tDamage() : action_(0), attacker_(0), value_(0), apply_(false) {}
    tDamage(const uint32_t action, const uint32_t attacker, const int32_t value, const uint16_t skill = 0)
        : action_(action), attacker_(attacker), value_(value), apply_(false), skill_(skill) {}

    uint32_t action_;
    uint32_t attacker_;
    int32_t value_;
    bool apply_;
    uint16_t skill_ = 0;  // a weapon skill's: shown as PAKWC_SKILL_DAMAGE to those in view
    // An area skill's states that landed with it, and its caster's INT.
    uint8_t effect_ = 0;
    uint16_t effect_int_ = 0;
  };

  struct Combat {
    static constexpr uint16_t max_concurrent_damage_damage = 300;

    bool addDamage(uint32_t attacker, uint32_t action, int32_t damage = 0, uint16_t skill = 0) {
      tDamage newDamage = tDamage(action, attacker, damage, skill);
      damage_.push_back(newDamage);
      return true;
    }

    std::vector<tDamage> damage_;
    std::vector<tDamage> damage_log_;
  };
}

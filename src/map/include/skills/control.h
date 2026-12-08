#pragma once

#include "entity.h"

#include <chrono>
#include <cstdint>

// States that change what one does (IsIgnoreSTATUS, CIngSTATUS::Proc):
// sleep and fainting stop it, damage wakes a sleeper, taunt turns a monster
// on its taunter, poison takes its value a second, disguise ends on an
// attack or a cast, the disguised and transparent are no target for
// enemies, the revived on a PvP map are not hurt for a while, and a damage
// shield gives back part of a monster's hits.
namespace Control {
bool has_state(const Registry&, Entity, uint16_t kind);
// Asleep or fainted: it does nothing.
bool is_stopped(const Registry&, Entity);
// Disguised or transparent.
bool is_hidden(const Registry&, Entity);
// The state of `kind` ends at the next expiry, which tells everyone.
void end(Registry&, Entity, uint16_t kind);
// Attacking or casting ends one's disguise (transparency stays).
void unmask(Registry&, Entity);
// Revived on a PvP zone's map (ING_REVIVE, status 57): nothing hurts it
// for 30 s or until it attacks.
void protect_revived(Registry&, Entity, std::chrono::steady_clock::time_point now);
constexpr auto revive_protection = std::chrono::seconds(30);
bool is_protected(const Registry&, Entity);
// A state just landed on `entity`: stopped, it stops and its cast is over
// (SetCMD_STOP, Del_ActiveSKILL); a taunted monster turns on `by`.
void state_landed(Registry&, Entity, Entity by);
// Damage wakes a sleeper: the state ends, those in view are told.
void wake(Registry&, Entity);
// A shielded player hit by monster `attacker` (a swing or a bolt) gives it
// back the shield skill's share of `damage` (Give_DAMAGE): within reach,
// unless the attacker is shielded too; shown at once.
void shield_back(Registry&, Entity shielded, Entity attacker, int32_t damage);
// Poison takes its value from the living who have it, never the last point.
// Nothing is sent: clients take the same off by themselves.
void poison(Registry&);
}  // namespace Control

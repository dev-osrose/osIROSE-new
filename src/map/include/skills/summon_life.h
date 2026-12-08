#pragma once

#include "components/combat.h"
#include "entity.h"

#include <cstdint>

class EntitySystem;

// A player's summon's life (CObjSUMMON): its life time, its death, what its
// damage earns, its gifts.
namespace Summon {
// Whether `entity` is a player's summon.
bool is_summon(const Registry&, Entity);
// Life time (status 43, CIngSTATUS::Proc) takes its value from each summon,
// once a second; one it would take the last of dies by its own hand.
void life_time(Registry&);
// `me` dies by its own hand (Add_DAMAGE: a hit on itself of its whole
// health), its life time over or its script's CommitSuicide.
void die_by_own_hand(Registry&, Entity me);
// A summon died: its share of its owner's limit is free again.
void gone(Registry&, Entity summon);
// Whom `attacker`'s hit counts for in a kill (Save_Damage): a summon's, half
// for its owner.
Component::tDamage credited(const Registry&, Entity attacker, Component::tDamage hit);
// GiveItemToOwner (AIACT34): `count` of item `code` (type × 1000 + id) for
// its owner, a player, handed over by hand_gifts.
void give_owner(Registry&, Entity me, int32_t code, int32_t count);
// The gifts waiting go to their owners' bags; none when there is no room.
void hand_gifts(EntitySystem&);
}  // namespace Summon

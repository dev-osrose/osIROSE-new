#pragma once

#include "cli_set_weight_req.h"
#include "entity.h"

#include <cstdint>

class EntitySystem;

// What a player carries and may carry (CUserDATA::Cal_MaxWEIGHT, shared by
// client and server). Loaded from 100 % it walks, from 110 % it cannot
// attack.
namespace Battle {

constexpr uint8_t walk_rate = 100;      // WEIGHT_RATE_WALK
constexpr uint8_t no_fight_rate = 110;  // WEIGHT_RATE_CANT_ATK

// Everything in the inventory, worn or not; a stack weighs its number.
uint32_t weight(const Registry& registry, Entity entity);
// 1100 + level × 5 + STR × 6 + AT_WEIGHT, STR with what the gear adds.
int32_t max_weight(const Registry& registry, Entity entity);
// What it carries in percent of what it may, at most 250; 0 for anything
// that is not a loaded character.
uint8_t weight_rate(const Registry& registry, Entity entity);

bool too_heavy_to_fight(const Registry& registry, Entity entity);
// From walk_rate a runner walks (the client stops running by itself).
void walk_if_loaded(Registry& registry, Entity entity);

// PAKCS_SET_WEIGHT_REQ: the client asks to look again; those in view are told
// the rate the server works out, not the client's.
void weight_request(EntitySystem& entitySystem, Entity entity, const RoseCommon::Packet::CliSetWeightReq& packet);

}  // namespace Battle

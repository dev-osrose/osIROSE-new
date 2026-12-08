#pragma once

#include "combat/damage.h"
#include "entity.h"
#include "items/drops.h"

#include "cli_pickup_item_req.h"
#include "srv_damage.h"

#include <chrono>
#include <optional>

class EntitySystem;

// What killed monsters leave on the ground, and picking it up (CObjITEM,
// classUSER::Pick_ITEM). A kill drops at most one thing within a metre of the
// monster, only when a player earned it: of its attackers that hit it in the
// last 10 seconds, the first to have hit it. That player, and its party as it
// was then, may take it for a minute; then anyone may, for 30 seconds more,
// after which it is gone.
namespace Items {
using Clock = std::chrono::steady_clock;

constexpr auto owned_for = std::chrono::seconds(60);    // ITEM_OBJ_LIVE_TIME - ITEM_OBJ_FREE_TIME
constexpr auto lies_for = std::chrono::seconds(90);     // ITEM_OBJ_LIVE_TIME
constexpr auto recent_hit = std::chrono::seconds(10);   // EXPIRED_DAMAGED_TIME
// How far from an item a player may pick it up: the client asks from 150,
// the rest is for lag. Past cheat_range no lag explains it.
constexpr float pickup_range = 300.f;
constexpr float cheat_range = 1000.f;

// `player` hit `monster` at `now`.
void record_hit(Registry&, Entity monster, Entity player, Clock::time_point now);
// The player who earned `monster`'s drop, or null.
Entity loot_owner(const Registry&, Entity monster, Clock::time_point now);

// Puts `drop` on the ground near `monster`, `owner`'s (and its party's) for a
// minute, without showing it: the killing PAKWC_DAMAGE carries what is
// returned. Null if the item tables lack it.
Entity lay_loot(EntitySystem&, Entity monster, Entity owner, const Drop& drop, Clock::time_point now,
                const Battle::Roll& roll);
// A field item as PAKWC_DAMAGE carries it.
RoseCommon::Packet::SrvDamage::DroppedItem dropped(const EntitySystem&, Entity field);
// Rolls and lays what `monster`, killed now, drops (its NPC data's rates),
// for the killing PAKWC_DAMAGE; none for nothing.
std::optional<RoseCommon::Packet::SrvDamage::DroppedItem> drop_loot(EntitySystem&, Entity monster,
                                                                    Clock::time_point now, const Battle::Roll& roll);

// Gives what lies on the ground as `item_id` to `receiver`, answering it
// (PAKWC_PICKUP_ITEM_REPLY); false when it has no room.
bool give(EntitySystem&, Entity receiver, Entity field, uint16_t item_id);
// Off the ground and gone (money shared out).
void take_up(Registry&, Entity field);

// PAKCS_PICKUP_ITEM_REQ: answered with PAKWC_PICKUP_ITEM_REPLY.
void pickup(EntitySystem&, Entity, uint16_t item_id, Clock::time_point now);
void pickup_item_packet(EntitySystem&, Entity, const RoseCommon::Packet::CliPickupItemReq&);
// Takes away what has lain long enough.
void tidy_loot(EntitySystem&, Clock::time_point now);
}  // namespace Items

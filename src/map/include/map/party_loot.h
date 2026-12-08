#pragma once

#include "entity.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <utility>

class EntitySystem;

// A party member picking up a drop its party has the right to (classUSER::
// Recv_cli_GET_FIELDITEM_REQ with Check_PartyRIGHT).
namespace Party {

// The rule bit giving drops to each member in turn (BIT_PARTY_RULE_ITEM_TO_ORDER).
constexpr uint8_t item_in_order = 0x80;

// Whose turn it is for a page of the bag, by party and page: the last
// member (by its place in the party) that got one (m_btItemORDERs).
struct Turns {
  std::map<std::pair<uint32_t, size_t>, size_t> last;
};

// Money shared among the members on this map (Share_MONEY), or, with items
// in order, the drop to the next member on this map (Give_Item2ORDER), the
// others told. False when the picker is to take it as anyone would.
bool pickup(EntitySystem& entitySystem, Entity picker, Entity field, uint16_t item_id);

}  // namespace Party

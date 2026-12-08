#pragma once

#include "combat/damage.h"
#include "entity.h"
#include "quests/quest_db.h"

#include <cstdint>
#include <chrono>
#include <optional>
#include <vector>

class EntitySystem;

// Running quest triggers (CQuestDATA::CheckQUEST in the client's
// Common/IO_Quest.cpp, its __SERVER branches). Conditions are checked in
// order and all have to hold; rewards then run in order, and the first that
// fails fails the trigger, keeping what ran before it (the game has no
// rollback). A trigger that fails and checks the next hands over to the next
// of its pattern; a reward that names a next trigger continues there.
//
// A condition on something this server does not have yet (parties,
// event objects, NPC variables, the map's time of day) does not hold; a
// reward it cannot give yet fails.
namespace QuestEngine {
// A townsperson on the character's map, as conditions select it.
struct Npc {
  uint16_t id = 0;
  float x = 0;
  float y = 0;
};

// What a run needs to know besides the character.
// An event object of the map: its entity, map block and id there, and
// where it stands.
struct EventHere {
  Entity entity = entt::null;
  int32_t block_x = 0;
  int32_t block_y = 0;
  uint16_t event_id = 0;
  float x = 0;
  float y = 0;
};

struct Context {
  // The world clock, in ticks of 10 s.
  uint32_t world_time = 0;
  // The map's time of day; none on a map without a day.
  std::optional<uint32_t> zone_time;
  // The NPC whose death event its client was just told of: a trigger of an
  // NPC's death runs only then.
  std::optional<uint16_t> event_npc;
  // The map's event objects, as condition 012 selects them.
  std::vector<EventHere> events;
  // A townsperson's trigger, with no player (reward 013): what needs one
  // fails (CheckQUEST with no user).
  bool alone = false;
  // When it runs, for what rewards leave for later.
  std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
  // When the client asked for the trigger: how near the NPC it selects must
  // be. None when the server runs it.
  std::optional<float> reach;
  // Townspeople on the character's map.
  std::vector<Npc> npcs;
  // This server's channel.
  uint16_t channel = 1;
  // Rolls the random conditions (below n); without it they hold.
  Battle::Roll roll;
};

// What the conditions so far picked out, for those after them and the
// rewards.
struct Selection {
  std::optional<uint8_t> slot;  // the selected quest's
  std::optional<uint16_t> npc;
  std::optional<size_t> event;  // which of Context::events
  // A condition only the server can check lacked its object.
  bool server_only = false;
  // This trigger's percent roll (0 to 100) for its random conditions; none
  // holds them all.
  std::optional<uint32_t> roll;
  // The trigger a reward said to continue with.
  std::optional<uint32_t> next;
};

enum class Outcome {
  Success,  // rewards were given: reply TRIGGER_SUCCESS
  Failed,   // nothing ran for want of what only the server sees: TRIGGER_FAIL
  Invalid,  // nothing ran: no reply at all
};

// Where a reward moves the character, after the reply.
struct Teleport {
  uint16_t map = 0;
  float x = 0;
  float y = 0;
  bool party = false;
};

struct Ran {
  Outcome outcome = Outcome::Invalid;
  // The trigger a success reply names: the first that ran (a check-next
  // follower when the one asked for failed), whose rewards the client
  // applies itself.
  uint32_t hash = 0;
  std::optional<Teleport> teleport;
};

// Whether `condition` holds for character `entity`; may select a quest or
// an NPC.
bool check(const Registry&, Entity, const Context&, Selection&, const QuestData::AnyCondition& condition);

// Gives `reward` to character `entity`, telling its client what it does not
// work out itself; false when it cannot be given.
bool give(EntitySystem&, Entity, const Context&, Selection&, const QuestData::AnyReward& reward,
          std::optional<Teleport>& teleport);

// Runs the trigger with hash `hash` for character `entity`.
Ran run(EntitySystem&, Entity, uint32_t hash, const Context&);
}  // namespace QuestEngine

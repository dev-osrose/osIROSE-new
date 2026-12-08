#pragma once

#include "entity.h"
#include "quests/engine.h"

#include "cli_quest_data_req.h"

#include <cstdint>
#include <optional>

class EntitySystem;

// PAKCS_QUEST_DATA_REQ (classUSER::Recv_cli_QUEST_REQ): a client drops a
// quest or runs a trigger. Adding a quest is no request a client may make
// (rewards add quests): it is refused.
namespace QuestRequests {
// How near the NPC a client's trigger selects must be.
inline constexpr float npc_reach = 6000;  // 60 m

void request(EntitySystem&, Entity, const RoseCommon::Packet::CliQuestDataReq&);

// What a run for `entity` on its map knows: the townspeople there, the world
// time, the dice; `reach` when its client asked.
QuestEngine::Context context(EntitySystem&, Entity, std::optional<float> reach);

// Runs trigger `hash` for `entity` (taking the death event its client was
// told of), and returns what ran; the reply and the move are the caller's.
QuestEngine::Ran run(EntitySystem&, Entity, uint32_t hash, std::optional<float> reach);

// A townsperson runs trigger `hash` with no player (reward 013).
QuestEngine::Ran run_alone(EntitySystem&, Entity npc, uint32_t hash);

// Runs trigger `hash` for `entity`, sends the reply (success naming the
// trigger that ran, failure, or nothing), then the move a reward asked for.
QuestEngine::Outcome trigger(EntitySystem&, Entity, uint32_t hash, std::optional<float> reach);
}  // namespace QuestRequests
